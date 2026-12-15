# Nightshift Chills

> **Prototype, not a medical device.** Built for the QNX Global Hackathon (Robotics & Medical).
> Patients are simulated. Not clinically validated, not certified.

Nightshift Chills runs bedside clinical decision support on **QNX 8.0**. Simulated bedside monitors
stream vital signs to a gateway. The gateway does two jobs:

1. **Safety check, always on.** It scores **NEWS2** (Royal College of Physicians 2017) on every reading,
   in C, with no network and no memory allocation. An alarm never waits on anything else.
2. **Guidance, on top.** When a patient's alarm starts, the gateway sends that patient's record and
   their live readings to **AHRQ CDS Connect CQL Services** and adds the returned card (for example
   sepsis guidance from NICE NG253) to the alarm.

If CQL Services is down, slow or wrong, the alarm still fires. Guidance is extra; it is never required.

```
monitor --patient john  ─┐
monitor --patient grace ─┼─ QNX messages ─▶ gateway ── NEWS2 safety check ─▶ alarm, at once
monitor --patient rosa  ─┘                     │
                                               └─ on a new alarm: records.json + live vitals (FHIR R4)
                                                  ─▶ POST /cds-services/<id>  (CQL Services, CDS Hooks)
                                                  ─▶ card text on that patient's next reply
```

The development work follows IEC 62304 / ISO 13485 / ISO 14971 practice: every rule threshold is
traced to a source, and the software of unknown provenance (SOUP), the risks and the tests are recorded.

## How to install on QNX

These steps start from a QNX 8.0 target with nothing of ours on it: no Node.js, no CQL Services, no
bedside programs. You run them from the development computer (Ubuntu 24.04 on WSL2), which builds
everything and copies it to the target. The target used here is the QEMU virtual machine made by
`scripts/setup-dev.sh`; a real x86_64 QNX 8.0 board works the same way once you know its IP address.

**1. Set up the development computer (once)**

You need a QNX account and the free license, and QNX SDP 8.0 installed in `~/qnx800` (updated to 8.0.6).
Then:

```sh
git clone https://github.com/Yati03/Nightshift-Chills.git ~/Nightshift-Chills
cd ~/Nightshift-Chills
./scripts/setup-dev.sh        # QEMU + KVM, SSH key, QNX VM image in ~/qnxvm, openqnx/oss ports in ~/oss
```

Restart WSL afterwards (`wsl --shutdown` from Windows) so the KVM group change takes effect.

**2. Start the QNX target and prepare it**

```sh
source ~/qnx800/qnxsdp-env.sh
cd ~/qnxvm && mkqnximage --run           # leave this window open
# in a second window:
cd ~/qnxvm && QNX_IP=$(mkqnximage --getip) && echo $QNX_IP
~/oss/scripts/target-bootstrap $QNX_IP   # installs the open source package manager on the target
ssh root@$QNX_IP '. /data/oss/etc/oss-env.sh && apk add nodejs npm && node -v'
```

**3. Install CQL Services on the target, with our rules**

```sh
cd ~ && git clone https://github.com/AHRQ-CDS/AHRQ-CDS-Connect-CQL-SERVICES.git cql-services
cd ~/Nightshift-Chills/bedside-cds
CQLS=~/cql-services
mkdir -p $CQLS/config/libraries/sepsis $CQLS/config/libraries/FHIRHelpers
cp cql/sepsis/BedsideSepsisFHIRv401.cql cql/sepsis/BedsideSepsisFHIRv401.json $CQLS/config/libraries/sepsis/
cp cql/sepsis/sepsis.json $CQLS/config/hooks/
cp ../AHRQ-CDS-Connect-CQL-SERVICES/config/libraries/breathing/FHIRHelpers.* $CQLS/config/libraries/FHIRHelpers/
scp -r $CQLS root@$QNX_IP:/data/cql-services
ssh root@$QNX_IP '. /data/oss/etc/oss-env.sh && cd /data/cql-services && npm install --omit=dev'
```

If the target has no internet access, run `npm install --omit=dev` in `~/cql-services` on the development
computer before the `scp`, and copy the folder with its `node_modules`.

**4. Build and install the bedside programs**

```sh
cd ~/Nightshift-Chills/bedside-cds
source ~/qnx800/qnxsdp-env.sh
make qnx                                       # build/qnx/: monitor, gateway, cqlcall, tests
scp build/qnx/* root@$QNX_IP:/data/
scp -r patients root@$QNX_IP:/data/
```

**5. Run it on the target**

One SSH window each, CQL Services first:

```sh
ssh root@$QNX_IP '. /data/oss/etc/oss-env.sh && cd /data/cql-services && npm start'
ssh root@$QNX_IP 'cd /data && ./gateway --service sepsis'
ssh -t root@$QNX_IP 'cd /data && ./monitor --patient john --fast'
```

The CQL Services startup list must show `BedsideSepsisFHIRv401:1.0.0` and the hook `sepsis`. Then check
the install with the unit tests and the end-to-end run in [How to test](#how-to-test).

## Repository layout

| Folder | What's in it |
| --- | --- |
| [`bedside-cds/`](bedside-cds/) | The C programs (monitor, gateway, safety check, CDS client), unit tests, test patients, CQL rules. **Start here.** |
| [`bedside-cds/cql/`](bedside-cds/cql/) | One folder per CQL service we wrote (currently `sepsis/`) |
| [`bedside-cds/patients/`](bedside-cds/patients/) | One folder per simulated patient: `records.json`, `vitals.csv`, `expected.json` |
| [`bedside-cds/results/`](bedside-cds/results/) | Saved test results (test evidence) |
| [`AHRQ-CDS-Connect-CQL-SERVICES/config/`](AHRQ-CDS-Connect-CQL-SERVICES/config/) | Our config files for CQL Services, including the minimal `breathing` example. The CQL Services code itself is not in this repo (see below). |
| [`scripts/`](scripts/) | `setup-dev.sh` rebuilds the Ubuntu/WSL2 + QNX dev environment, `capture-env.sh` records it |
| [`env/`](env/) | Recorded tool versions of the dev environment (output of `capture-env.sh`) |

## Prerequisites

| For | You need |
| --- | --- |
| Building and unit tests | A C compiler (`cc`) and `make`, on macOS or Linux |
| CQL tests and live guidance | Node.js 18 or later, and a clone of [AHRQ CDS Connect CQL Services](https://github.com/AHRQ-CDS/AHRQ-CDS-Connect-CQL-SERVICES) next to this repo |
| Building for QNX | QNX SDP 8.0 in `~/qnx800` (free QNX account and license). `scripts/setup-dev.sh` sets up Ubuntu 24.04 on WSL2, the QEMU QNX image and the `openqnx/oss` ports |

## How to test

All commands run from `bedside-cds/` unless noted.

### 1. Unit tests (no network, no CQL Services)

**First on the Mac** (the development computer):

```sh
make mac     # builds monitor, gateway, cqlcall and the tests into build/mac/
make test    # 95 checks: test_safety 54, test_cards 12, test_fhir 29. All must pass.
```

**Now on QNX** (the target). Build the same tests with the QNX compiler, copy them over and run them
there:

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx                                   # builds everything, tests included, into build/qnx/
scp build/qnx/test_* root@<QNX-IP>:/data/
ssh root@<QNX-IP> 'cd /data && ./test_safety && ./test_cards && ./test_fhir'
```

Expected on QNX: the same 95 checks, all passing.

`test_safety` covers the NEWS2 scoring and alarm levels, `test_cards` the reading of CQL Services
answers, `test_fhir` the FHIR request the gateway builds.

### 2. CQL rule tests (CQL Services running)

Start CQL Services with our rules installed (see [Adding a CQL service](#adding-a-cql-service), step 5),
then:

```sh
node tools/run-cql-tests.mjs --out results/cql-test-results.md
```

Expected: `15 of 15 patients passed`. Each patient's `expected.json` names the service to call and the
cards that must come back (indicator, words that must and must not appear). The results file is the test
evidence; commit it when it changes.

One request by hand, without a monitor:

```sh
./build/mac/cqlcall sepsis --patient grace --vitals 26,85,13,118,95,35.8   # RR,SBP,GCS,HR,SpO2,Temp; '-' = missing
./build/mac/cqlcall sepsis --patient grace --vitals 26,85,13 --print-request  # show the FHIR request only
```

### 3. End to end (several patients at once)

One window each, gateway first:

```sh
cd ../CQL_Services/AHRQ-CDS-Connect-CQL-SERVICES && npm start      # window 1
./build/mac/gateway --service sepsis                               # window 2
./build/mac/monitor --patient john --fast                          # window 3, 4, ...
./build/mac/monitor --patient rosa --fast --dropout 0.05           # sensor failures 5% of the time
```

Then stop CQL Services while monitors run: alarms must keep showing, with "Detailed guidance unavailable".
Monitor options and the meaning of each screen marker are in [`bedside-cds/README.md`](bedside-cds/README.md).

### 4. On QNX

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx
scp build/qnx/* root@<QNX-IP>:/data/
scp -r patients root@<QNX-IP>:/data/
```

Run from `/data` on the target (or pass `--patients /data/patients`). On QNX, `common/transport.c` uses
native QNX message passing; on macOS/Linux it uses a Unix socket. CQL Services runs on the target with
Node from the `openqnx/oss` ports (`apk add nodejs npm`).

## Where to find documentation

**In this repo**

| Document | What it covers |
| --- | --- |
| [`bedside-cds/README.md`](bedside-cds/README.md) | Programs, monitor options, screen markers, gateway behaviour (alarm latching, timeouts), adding a patient, known limits |
| [`bedside-cds/cql/sepsis/README.md`](bedside-cds/cql/sepsis/README.md) | The sepsis service: its cards, how to install it, the 15 test patients |
| [`bedside-cds/cql/sepsis/SOURCES.md`](bedside-cds/cql/sepsis/SOURCES.md) | Every threshold and recommendation traced to NEWS2, NICE NG253, SSC 2021 or Sepsis-3, plus our design choices and the LOINC/SNOMED/RxNorm codes used |
| [`bedside-cds/results/cql-test-results.md`](bedside-cds/results/cql-test-results.md) | Latest CQL test run, with full card text |
| [`env/`](env/) | Exact host and target tool versions |
| Comments at the top of each `.c` file | Usage and design of that program |

**Team workspace (not in this repo)**

- **SaMD documents** (IEC 62304 / ISO 13485): software development plan, SOUP register, architecture.
- **Task boards**: Notion workspaces "Night Shift Chill" (tasks) and "Night Time Chills" (build board).

**Upstream**

- CQL Services: <https://github.com/AHRQ-CDS/AHRQ-CDS-Connect-CQL-SERVICES>
- CDS Hooks: <https://cds-hooks.org>, CQL: <https://cql.hl7.org>, FHIR R4: <https://hl7.org/fhir/R4/>

## CDS design in bedside-cds

### [bedside-cds/README.md](bedside-cds/README.md): the programs and how they behave

- **Programs:** `monitor` plays one patient's `vitals.csv` with random variation (one per terminal).
  `gateway` serves all monitors, runs the NEWS2 safety check and asks CQL Services on a new alarm.
  `cqlcall` sends one request to CQL Services without a monitor. `test_safety`, `test_cards` and
  `test_fhir` are the unit tests.
- **Code layout:** `common/` (message format, QNX messaging or a Unix socket on Mac), `safety/` (NEWS2, no
  network, no memory allocation), `cds/` (HTTP, FHIR request, cards, JSON), `gateway/`, `monitor/`,
  `tools/`, `tests/`, `cql/`, `patients/`, `results/`.
- **Monitor options:** `--patient`, `--fast`, `--loop`, `--no-noise`, `--dropout P` (sensor failures),
  `--seed N` (repeat a run), `--patients <folder>`.
- **Screen markers:** blank (NEWS2 0–4), `!` (one parameter scores 3), `!!` (NEWS2 5–6, CQL asked),
  `!!!` (NEWS2 7+, CQL asked again if it went up), `?` (a reading is missing), `XX` (no connection to the
  safety service: check the patient by hand).
- **Gateway behaviour:** one state per patient. An alarm stays on until the patient has been below MEDIUM
  for 5 readings in a row, so a value near a limit doesn't trigger a new request every minute. The
  patient's record is sent as is, except stored vital signs, which are replaced by the live ones. If CQL
  Services is down or takes over 2 s, the alarm still shows with "Detailed guidance unavailable".
- **Adding a patient:** copy a folder in `patients/` and edit `records.json` (FHIR, CDS Hooks format; the
  ids must match the folder name), `vitals.csv` (one row per checkpoint, `-` = sensor not reporting) and
  `expected.json` (the cards the test must see).
- **Known limits:** single-threaded gateway (alarms delayed by the CQL wait, never lost), no oxygen sensor
  (room air assumed), NEWS2 SpO2 scale 2 not implemented.

### [SOURCES.md](bedside-cds/cql/sepsis/SOURCES.md): where the sepsis rule's numbers come from

- **Four sources:** NEWS2 (Royal College of Physicians 2017), NICE NG253 (suspected sepsis, age 16+),
  Surviving Sepsis Campaign 2021 and Sepsis-3 (2016). Scope follows NICE NG253: adults, not pregnant,
  acute hospital.
- **NEWS2 score:** every scoring band (breathing, SpO2, oxygen, blood pressure, pulse, temperature,
  consciousness) comes from NEWS2 Chart 1. GCS below 15 counts as new confusion (our design choice,
  because the monitor reports GCS).
- **When the rule thinks sepsis:** NEWS2 5 or more with signs of infection (NEWS2). Signs of infection are
  a temperature above 38.0 °C or below 36.0 °C (Sepsis-3), or pneumonia, urinary infection or cellulitis
  in the record (our demo list).
- **Risk level:** HIGH for NEWS2 7+, or 5–6 with a single 3-point reading, or 5–6 with lactate over 2
  (NICE NG253). Otherwise moderate. NEWS2 is used instead of qSOFA, as SSC 2021 advises.
- **Card actions:** urgent review, lactate and blood cultures, antibiotics within 1 hour (high) or 3 hours
  (moderate), fluid boluses, how often to recalculate NEWS2, the septic shock target, and risk notes for
  age, chronic conditions, heart failure and beta-blockers. Each is traced to NICE NG253 or SSC 2021; the
  beta-blocker note rests on a weaker source and is flagged as such.
- **Our safety choices:** a reading in the wrong unit counts as missing; missing readings make the score
  a minimum and are listed; an "Incomplete vital signs" card appears instead of silence; only the latest
  reading is used.
- **Codes:** LOINC for the vital signs, oxygen flow and lactate, SNOMED CT for the conditions, RxNorm for
  metoprolol.
- **Not used on purpose:** the ESC heart failure guidelines (they don't allow use in software without
  permission) and qSOFA as the trigger.

## Adding a CQL service

A "service" is a CQL library plus a CDS Hooks file that tells CQL Services which cards to return. The
gateway calls one service, by id, at `POST /cds-services/<id>`. The steps below use `<id>` for your
service's id (for example `aki`), and `../CQL_Services/AHRQ-CDS-Connect-CQL-SERVICES` as the
CQL Services folder; adjust it to yours.

The smallest complete example is `breathing` in
[`AHRQ-CDS-Connect-CQL-SERVICES/config/`](AHRQ-CDS-Connect-CQL-SERVICES/config/). The full one is
[`bedside-cds/cql/sepsis/`](bedside-cds/cql/sepsis/).

### 1. Know what the gateway sends

The request is the patient's `patients/<name>/records.json` (CDS Hooks format), with its stored vital
signs replaced by the live readings. Your CQL can use:

- **`Patient`**, **`Condition`**, **`MedicationRequest`** and non-vital **`Observation`**s (labs such as
  lactate, oxygen flow) exactly as they are in `records.json`.
- **Live vital signs** as `Observation`s with these codes and UCUM units. A sensor that is not reporting
  is **left out**, not sent as zero.

| Vital sign | LOINC | UCUM unit |
| --- | --- | --- |
| Respiratory rate | 9279-1 | `/min` |
| Systolic blood pressure | 8480-6 | `mm[Hg]` |
| Glasgow coma score total | 9269-2 | `{score}` |
| Heart rate | 8867-4 | `/min` |
| Oxygen saturation | 59408-5 | `%` |
| Body temperature | 8310-5 | `Cel` |

Anything else you need (a new lab, a new condition) must be in the test patients' `records.json`.
A new *live* sensor needs changes in C (`common/vitals.h`, `cds/fhir.c`, `monitor/monitor.c`) and new
unit tests.

### 2. Write the rule

Create `bedside-cds/cql/<id>/` with your `.cql` file. Follow the pattern of `breathing.cql`:

```cql
library MyRuleFHIRv401 version '1.0.0'          // the hook file refers to this name and version

using FHIR version '4.0.1'
include FHIRHelpers version '4.0.1' called FHIRHelpers

codesystem "LOINC": 'http://loinc.org'
code "Respiratory rate": '9279-1' from "LOINC"

context Patient

define "Breathing":
  FHIRHelpers.ToQuantity(First([Observation: "Respiratory rate"]).value as FHIR.Quantity)

define "ShowCard":                               // a Boolean per card
  "Breathing" >= 22 '/min'

define "Message":                                // a String for the card text
  'Breathing is ' + ToString("Breathing".value) + ' per minute'
```

Rules we hold every service to (patient safety):

- **Missing is never normal.** If a reading the rule needs is absent, say so (the sepsis rule returns an
  "Incomplete vital signs" card) instead of staying silent.
- **Check units.** A value in an unexpected unit counts as missing; it is never converted by guess.
- **Use only the latest reading** of each vital sign.
- **Trace every threshold and recommendation** to a source in a `SOURCES.md` next to the rule. Mark your
  own choices as design choices.
- Card text ends with "Screening aid only (prototype): clinical judgement comes first."

### 3. Compile it to ELM JSON

CQL Services runs the compiled form (ELM JSON), not the `.cql`:

```sh
node path/to/cql-compiler/cql2json.mjs bedside-cds/cql/<id>/MyRuleFHIRv401.cql
```

Any CQL-to-ELM translator that outputs ELM JSON works. Recompile every time you change the `.cql`, and
commit both files.

### 4. Write the hook file

Create `bedside-cds/cql/<id>/<id>.json` (copy `sepsis.json`):

```json
{
  "id": "<id>",
  "hook": "patient-view",
  "title": "...",
  "description": "...",
  "prefetch": {
    "Patient": "Patient/{{context.patientId}}",
    "Observation": "Observation?patient={{context.patientId}}",
    "Condition": "Condition?patient={{context.patientId}}",
    "MedicationRequest": "MedicationRequest?patient={{context.patientId}}"
  },
  "_config": {
    "cards": [
      {
        "conditionExpression": "ShowCard",
        "card": { "summary": "...", "indicator": "warning", "detail": "${Message}",
                  "source": { "label": "...", "url": "..." } }
      }
    ],
    "cql": { "library": { "id": "MyRuleFHIRv401", "version": "1.0.0" } }
  }
}
```

- `id` is what goes in the URL and after `--service`.
- Each card appears when its `conditionExpression` (a Boolean `define`) is true. `${Name}` inserts the
  value of a `define`.
- `indicator` is `info`, `warning` or `critical`.
- **The gateway shows only the first card**, so list cards from most to least urgent and make sure at
  most one is true at a time.

### 5. Install it in CQL Services

```sh
CQLS=../CQL_Services/AHRQ-CDS-Connect-CQL-SERVICES       # from bedside-cds/
mkdir -p $CQLS/config/libraries/<id>
cp cql/<id>/*.cql cql/<id>/*.json $CQLS/config/libraries/<id>/
mv $CQLS/config/libraries/<id>/<id>.json $CQLS/config/hooks/
```

CQL Services also needs `FHIRHelpers` 4.0.1 (ELM JSON) somewhere under `config/libraries/`; one copy is
enough (there is one in our `breathing` folder). Restart CQL Services (`npm start`). The startup list must
show `MyRuleFHIRv401:1.0.0` and the hook `<id>`.

### 6. Add test patients

For each case your rule must handle (card shown, no card, every missing sensor that matters, a wrong
unit), add a folder under `bedside-cds/patients/` as described in
[`bedside-cds/README.md`](bedside-cds/README.md#adding-a-patient). In its `expected.json`, set
`"service": "<id>"` and list the expected cards:

```json
{
  "patient": "zoe",
  "about": "What this case tests, and the expected score.",
  "service": "<id>",
  "expected_cards": [
    { "indicator": "warning",
      "summary_contains": ["..."],
      "detail_contains": ["..."],
      "detail_not_contains": [] }
  ]
}
```

`"expected_cards": []` means no card must come back. `context.patientId` in `records.json` and the
Patient `id` must equal the folder name.

### 7. Run the tests

```sh
node tools/run-cql-tests.mjs --out results/cql-test-results.md    # all patients, all services
./build/mac/cqlcall <id> --patient zoe --vitals 24,95,15           # one request by hand
./build/mac/gateway --service <id>                                 # end to end, with monitors
```

### 8. Update the records

Add the service to the SaMD documents: the architecture (the new service and what it reads) and, if it
brings in new third-party software, the SOUP register. Commit the new `results/cql-test-results.md`.

## Known limits

- The gateway calls **one** service (`--service <id>`) and shows **one** card per patient.
- The gateway is single-threaded: while it waits for CQL Services (at most `--timeout-ms`, default
  2000 ms), other monitors' readings wait too. Alarms are delayed, never lost.
- The monitor has no oxygen sensor; the safety check assumes room air. NEWS2 SpO2 scale 2 is not
  implemented.
- CQL Services speaks plain HTTP with no authentication. Keep it on localhost or an isolated network.

## Team

Yann and Nizar.

## Sources

References in APA style (7th edition).

**Software and code used to set up and build the project**

- Agency for Healthcare Research and Quality. (n.d.). *AHRQ CDS Connect CQL Services* [Computer
  software; Apache License 2.0]. GitHub. https://github.com/AHRQ-CDS/AHRQ-CDS-Connect-CQL-SERVICES
- BlackBerry QNX. (n.d.). *QNX Software Development Platform* (Version 8.0) [Computer software].
  https://www.qnx.com/developers/
- Canonical. (2024). *Ubuntu* (Version 24.04 LTS) [Operating system]. https://ubuntu.com/
- Microsoft. (n.d.). *Windows Subsystem for Linux (WSL 2)* [Computer software].
  https://learn.microsoft.com/windows/wsl/
- OpenJS Foundation. (n.d.). *Node.js* (LTS) [Computer software]. https://nodejs.org/
- openqnx. (n.d.). *oss: Open source ports for QNX* [Computer software]. GitHub.
  https://github.com/openqnx/oss
- QEMU Project. (2024). *QEMU* (Version 8.2.2) [Computer software]. https://www.qemu.org/

**Data standards and terminologies**

- HL7 International. (2019). *FHIR Release 4* (Version 4.0.1). https://hl7.org/fhir/R4/
- HL7 International. (n.d.). *CDS Hooks*. https://cds-hooks.org/
- HL7 International. (n.d.). *Clinical Quality Language (CQL)*. https://cql.hl7.org/
- National Library of Medicine. (n.d.). *RxNorm*. https://www.nlm.nih.gov/research/umls/rxnorm/
- Regenstrief Institute. (2026). *LOINC* (Version 2.83) [Data set]. https://loinc.org/
- Regenstrief Institute. (n.d.). *The Unified Code for Units of Measure (UCUM)*. https://ucum.org/
- SNOMED International. (n.d.). *SNOMED CT*. https://www.snomed.org/

**Clinical sources for the sepsis rule** (detail in [SOURCES.md](bedside-cds/cql/sepsis/SOURCES.md))

- Evans, L., Rhodes, A., Alhazzani, W., Antonelli, M., Coopersmith, C. M., French, C., Machado, F. R.,
  McIntyre, L., Ostermann, M., Prescott, H. C., Schorr, C., Simpson, S., Wiersinga, W. J., Alshamsi, F.,
  Angus, D. C., Arabi, Y., Azevedo, L., Beale, R., Beilman, G., ... Levy, M. (2021). Surviving Sepsis
  Campaign: International guidelines for management of sepsis and septic shock 2021. *Critical Care
  Medicine, 49*(11), e1063–e1143. https://doi.org/10.1097/CCM.0000000000005337
- National Institute for Health and Care Excellence. (2016). *Suspected sepsis: Recognition, diagnosis
  and early management* (NICE Guideline NG51). https://www.nice.org.uk/guidance/ng51
- National Institute for Health and Care Excellence. (2025, November 19). *Suspected sepsis in people
  aged 16 or over: Recognition, assessment and early management* (NICE Guideline NG253).
  https://www.nice.org.uk/guidance/ng253
- Relias Media. (2010, July 1). Beta blockers may mask symptoms in septic elders.
  https://www.reliasmedia.com/articles/19497-beta-blockers-may-mask-symptoms-in-septic-elders
- Royal College of Physicians. (2017). *National Early Warning Score (NEWS) 2: Standardising the
  assessment of acute-illness severity in the NHS* (Updated report of a working party).
  https://www.rcp.ac.uk/resources/national-early-warning-score-news-2/
- Singer, M., Deutschman, C. S., Seymour, C. W., Shankar-Hari, M., Annane, D., Bauer, M., Bellomo, R.,
  Bernard, G. R., Chiche, J.-D., Coopersmith, C. M., Hotchkiss, R. S., Levy, M. M., Marshall, J. C.,
  Martin, G. S., Opal, S. M., Rubenfeld, G. D., van der Poll, T., Vincent, J.-L., & Angus, D. C. (2016).
  The Third International Consensus Definitions for Sepsis and Septic Shock (Sepsis-3). *JAMA, 315*(8),
  801–810. https://doi.org/10.1001/jama.2016.0287

**Regulatory standards followed**

- International Electrotechnical Commission. (2015). *Medical device software: Software life cycle
  processes* (IEC 62304:2006+AMD1:2015).
- International Organization for Standardization. (2016). *Medical devices: Quality management
  systems: Requirements for regulatory purposes* (ISO 13485:2016).
- International Organization for Standardization. (2019). *Medical devices: Application of risk
  management to medical devices* (ISO 14971:2019).
