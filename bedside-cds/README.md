# Bedside CDS on QNX

> **Prototype, not a medical device.** Patients are simulated. Not certified.

Simulated bedside monitors send vital signs to a gateway. The gateway scores **NEWS2** on every reading
(the safety check, instant, no network) and, when a patient's alarm starts, asks **CQL Services** for
sepsis guidance using **that patient's own record** plus the live readings.

```
monitor --patient john  ─┐
monitor --patient grace ─┼─ QNX messages ─▶ gateway: NEWS2 safety check ─▶ reply at once
monitor --patient rosa  ─┘                     └─ on a new alarm: patients/<name>/records.json
                                                  + live readings ─▶ CQL Services (sepsis rule)
                                                  ─▶ card text on that patient's next reply
```

| Program | What it does |
| --- | --- |
| `monitor` | One simulated bedside monitor. Plays a patient's `vitals.csv`, with random variation. Run one per terminal. |
| `gateway` | Serves all monitors at once. NEWS2 safety check, per-patient alarm state, asks CQL Services on a new alarm. |
| `cqlcall` | Test tool: one request to CQL Services, without a monitor. |
| `test_safety`, `test_cards`, `test_fhir` | Unit tests (95 checks). |

## Folder layout

```
common/      vitals.h (message format), transport.* (QNX messaging on QNX, Unix socket on Mac)
safety/      the NEWS2 safety check: small, no network, no memory allocation
cds/         talking to CQL Services: http.*, fhir.* (builds the request), cards.*, json.*
gateway/     gateway.c (main loop, per-patient state), advice.* (asks CQL Services)
monitor/     monitor.c (patient story, randomness, screen)
tools/       cqlcall.c, run-cql-tests.mjs
tests/       unit tests
cql/sepsis/  the sepsis rule + hook for CQL Services, with SOURCES.md
patients/    one folder per patient: records.json, vitals.csv, expected.json
results/     saved test results
```

## Build and test

```sh
make mac        # builds into build/mac/
make test       # 95 unit checks, all must pass
```

## Run several patients at once

1. **CQL Services** (window 1), with the sepsis rule installed (see `cql/sepsis/README.md`): `npm start`
2. **Gateway** (window 2), from this folder: `./build/mac/gateway --service sepsis`
3. **One monitor per patient**, each in its own window, from this folder:

```sh
./build/mac/monitor --patient john --fast
./build/mac/monitor --patient grace --fast
./build/mac/monitor --patient rosa --fast --dropout 0.05
```

Start the gateway first. Monitors can be started and stopped at any time.

### Monitor options

| Option | Meaning |
| --- | --- |
| `--patient <name>` | Play `patients/<name>/vitals.csv`. Without it: the built-in demo patient. |
| `--fast` | 0.2 s per patient-minute instead of 2 s |
| `--loop` | Start the story again when it ends |
| `--no-noise` | No random variation (exactly the CSV values) |
| `--dropout P` | Each sensor fails a reading with probability P, e.g. `0.05` = 5% |
| `--seed N` | Repeat exactly the same random run (the seed is printed at the start) |
| `--patients <folder>` | Where patient folders are (default `patients`) |

After the story ends, the monitor keeps the last values for 5 more minutes, so guidance asked for on
the last minute still arrives.

### What the screen shows

| Marker | Level (NEWS2, Royal College of Physicians 2017) | Response |
| --- | --- | --- |
| (blank) | OK, NEWS2 0 / LOW, NEWS2 1–4 | routine / nurse to assess |
| `  !` | LOW-MEDIUM: a single parameter scores 3 | urgent ward review |
| ` !!` | MEDIUM: NEWS2 5–6 | urgent clinician review, **CQL asked** |
| `!!!` | HIGH: NEWS2 7+ | emergency response, **CQL asked again if it went up from MEDIUM** |
| `  ?` | INCOMPLETE DATA: a reading is missing and the rest don't reach 5 | measure now |
| `XX` | NO CONNECTION TO SAFETY SERVICE (technical alarm) | check the patient manually |

`Guidance for <name>:` lines are the CQL Services card for that patient.

### Gateway behaviour

- One state per patient: alarm active or not, guidance waiting, the patient's record.
- **Alarm latching:** an alarm stays active until the patient has been below MEDIUM for 5 readings in a
  row, so values hovering near a limit don't send a new CQL request every minute.
- **The patient's record is used as is**, except the stored vital signs in `prefetch.Observation`: those
  are replaced by the live readings, so a sensor that's missing now counts as missing. Labs (lactate),
  oxygen, conditions and medications are kept.
- If CQL Services is down or slow (2 s timeout), the alarm still shows, with "Detailed guidance unavailable".
- If a patient has no `records.json`, the gateway says so in the guidance line. The alarm still works.

## Test the CQL side without monitors

```sh
node tools/run-cql-tests.mjs --out results/cql-test-results.md      # all 15 patients, expect 15 of 15
./build/mac/cqlcall sepsis --patient grace --vitals 26,85,13,118,95,35.8
```

## Adding a patient

Copy a folder in `patients/` and edit:
- `records.json`: who they are (FHIR, CDS Hooks request format). `context.patientId` and the Patient `id`
  must equal the folder name.
- `vitals.csv`: `minute,heart_rate,systolic_bp,resp_rate,gcs,spo2,temp`, one row per checkpoint, `-` for a
  sensor not reporting. A `-` also covers the minutes since the previous row, so put a row with a value just
  before the minute a sensor fails.
- `expected.json`: the cards the test runner should see.

## On QNX

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx
scp build/qnx/* root@<QNX-IP>:/data/
scp -r patients root@<QNX-IP>:/data/
```
On QNX, run from `/data` so `patients/` is found (or use `--patients /data/patients`). `common/transport.c`
uses real QNX message passing, which serves several monitors natively. The build links `-lsocket`. The QNX
half has not been compiled here (no QNX toolchain in this environment).

## Known limits

- The gateway is single-threaded: while it waits for CQL Services (about 0.1 s, at most `--timeout-ms`),
  other monitors' readings wait too. Their alarms are delayed by that much, never lost.
- The monitor has no oxygen sensor, so the safety check assumes room air. A patient's record can still say
  they're on oxygen (Peter), and the CQL rule counts it.
- SpO2 scale 2 (target 88–92%) is not implemented.
