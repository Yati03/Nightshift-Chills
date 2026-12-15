/*
 * cqlcall.c - test tool: talk to CQL Services from C, without the monitor.
 *
 * Use it to check each piece on its own before running the full chain.
 *
 *   ./cqlcall statin-use --file <saved-request.json>
 *        send a saved request file as-is (Test A: does the HTTP code work?)
 *
 *   ./cqlcall cond-med-count-r4 --vitals 24,95,15
 *        build the FHIR request from these readings and send it
 *        (Test D: does CQL Services accept our FHIR?)
 *
 *   ./cqlcall sepsis --vitals 24,95,-
 *        "-" means that reading is missing
 *
 *   ./cqlcall sepsis --patient grace --vitals 26,85,13,118,95,35.8
 *        use patients/grace/records.json (her record, labs, conditions) with
 *        these live readings in place of the stored ones - exactly what the
 *        gateway sends for her
 *
 *   ./cqlcall any --vitals 24,95,15 --print-request
 *        only print the request we would send (to read it, or save it
 *        to a file and try it with node client / curl)
 *
 * --vitals order: RR,SBP,GCS[,HR,SPO2,TEMP]   e.g. 24,95,15,118,93,38.6
 * Other options: --raw (print the whole answer), --patients <folder>, --host, --port, --timeout-ms
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/vitals.h"
#include "../cds/http.h"
#include "../cds/fhir.h"
#include "../cds/cards.h"

static char request[512 * 1024];
static char response[256 * 1024];

static void usage(const char *prog)
{
    fprintf(stderr,
            "usage: %s <service-id> [--file <json> | [--patient <name>] [--vitals RR,SBP,GCS[,HR,SPO2,TEMP]]]\n"
            "       [--patients <folder>] [--print-request] [--raw] [--host <ip>] [--port <n>] [--timeout-ms <n>]\n",
            prog);
}

/* One field of --vitals: a number, or "-" for missing. Temperature may
 * have one decimal (38.6) and is stored in tenths. */
static int parse_field(const char *s, int tenths, int32_t *out)
{
    if (!strcmp(s, "-")) { *out = VITAL_MISSING; return 0; }
    char *end;
    double d = strtod(s, &end);
    if (end == s || *end) return -1;
    *out = (int32_t)(tenths ? d * 10.0 + 0.5 : d + 0.5);
    return 0;
}

static int parse_vitals(const char *arg, vitals_msg_t *v)
{
    char tmp[128];
    snprintf(tmp, sizeof tmp, "%s", arg);
    int32_t *slots[6] = { &v->resp_rate, &v->systolic_bp, &v->gcs,
                          &v->heart_rate, &v->spo2, &v->temp_c_x10 };
    int i = 0;
    for (char *tok = strtok(tmp, ","); tok; tok = strtok(NULL, ",")) {
        if (i >= 6 || parse_field(tok, i == 5, slots[i]) == -1) return -1;
        i++;
    }
    return i >= 3 ? 0 : -1;
}

int main(int argc, char **argv)
{
    if (argc < 2 || argv[1][0] == '-') { usage(argv[0]); return 2; }
    const char *service = argv[1];
    const char *file = NULL, *vitals = NULL, *host = "127.0.0.1";
    const char *patient = NULL, *patients_dir = "patients";
    int port = 3000, timeout_ms = 5000, print_only = 0, raw = 0;

    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--print-request")) { print_only = 1; continue; }
        if (!strcmp(a, "--raw"))           { raw = 1; continue; }
        if (i + 1 >= argc) { usage(argv[0]); return 2; }
        const char *val = argv[++i];
        if      (!strcmp(a, "--file"))       file = val;
        else if (!strcmp(a, "--vitals"))     vitals = val;
        else if (!strcmp(a, "--patient"))    patient = val;
        else if (!strcmp(a, "--patients"))   patients_dir = val;
        else if (!strcmp(a, "--host"))       host = val;
        else if (!strcmp(a, "--port"))       port = atoi(val);
        else if (!strcmp(a, "--timeout-ms")) timeout_ms = atoi(val);
        else { usage(argv[0]); return 2; }
    }
    if (file && (vitals || patient)) { fprintf(stderr, "use --file, or --patient/--vitals, not both\n"); return 2; }

    /* Build or load the request. */
    if (file) {
        FILE *f = fopen(file, "rb");
        if (!f) { perror(file); return 1; }
        size_t n = fread(request, 1, sizeof request - 1, f);
        int too_big = !feof(f);
        fclose(f);
        if (too_big) { fprintf(stderr, "%s: file too big\n", file); return 1; }
        request[n] = '\0';
    } else {
        /* Default: a sick patient, all readings present. */
        vitals_msg_t v = { .type = MSG_VITALS, .seq = 1,
                           .resp_rate = 24, .systolic_bp = 95, .gcs = 15,
                           .heart_rate = 118, .spo2 = 93, .temp_c_x10 = 386 };
        if (vitals && parse_vitals(vitals, &v) == -1) {
            fprintf(stderr, "bad --vitals '%s' (expected RR,SBP,GCS[,HR,SPO2,TEMP], '-' = missing)\n",
                    vitals);
            return 2;
        }
        if (patient) {
            /* The patient's record from the patients/ folder, live readings swapped in. */
            static char record[256 * 1024];
            char path[512], err[200];
            snprintf(path, sizeof path, "%s/%s/records.json", patients_dir, patient);
            FILE *f = fopen(path, "rb");
            if (!f) { perror(path); return 1; }
            size_t n = fread(record, 1, sizeof record - 1, f);
            fclose(f);
            record[n] = '\0';
            snprintf(v.patient_id, sizeof v.patient_id, "%s", patient);
            if (fhir_build_from_record(record, &v, request, sizeof request, err, sizeof err) < 0) {
                fprintf(stderr, "%s: %s\n", path, err);
                return 1;
            }
        } else if (fhir_build_request(&v, request, sizeof request) < 0) {
            fprintf(stderr, "request too big\n");
            return 1;
        }
    }

    if (print_only) {
        fputs(request, stdout);
        return 0;
    }

    /* Send it. */
    char path[160], err[200];
    snprintf(path, sizeof path, "/cds-services/%s", service);
    printf("POST http://%s:%d%s (%zu bytes)\n", host, port, path, strlen(request));

    http_response_t resp;
    if (http_post_json(host, port, path, request, timeout_ms,
                       response, sizeof response, &resp, err, sizeof err) == -1) {
        printf("FAILED: %s\n", err);
        return 1;
    }
    printf("HTTP status: %d\n", resp.status);
    if (raw || resp.status != 200)
        printf("Body:\n%s\n", resp.body);
    if (resp.status != 200)
        return 1;

    cards_result_t cards;
    if (cards_parse(resp.body, &cards) == -1) {
        printf("The answer is not a CDS Hooks cards list.\n");
        return 1;
    }
    printf("Cards: %d\n", cards.count);
    if (cards.count > 0) {
        printf("Indicator: %s\n", cards.indicator);
        printf("Summary:   %s\n", cards.summary);
        printf("Detail:    %s\n", cards.detail);
    } else {
        printf("(no recommendation for this patient)\n");
    }
    return 0;
}
