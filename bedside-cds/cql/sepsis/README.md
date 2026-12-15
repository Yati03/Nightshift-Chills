# Sepsis service for CQL Services

> Prototype for a hackathon. Not a medical device, not clinically validated.

Asked by the bedside gateway when its alarm starts. It:

1. scores **NEWS2** from the live vital signs (Royal College of Physicians 2017),
2. checks for **signs of infection** (fever or low temperature, or an infection in the record),
3. if NEWS2 is 5 or more with signs of infection, returns a **sepsis card** with the risk level and next
   steps from **NICE NG253** and the **Surviving Sepsis Campaign 2021**, adjusted for the patient's record
   (age, diabetes, heart failure, beta-blocker, lactate),
4. if a reading is missing and no sepsis card applies, returns an **"incomplete vital signs"** card instead
   of staying silent.

Every threshold and recommendation is traced to its source in [SOURCES.md](SOURCES.md).

## Files

| File | What it is | Goes in CQL Services |
| --- | --- | --- |
| `BedsideSepsisFHIRv401.cql` | The rule (written by hand) | `config/libraries/sepsis/` |
| `BedsideSepsisFHIRv401.json` | The rule, compiled (generated with `cql2json.mjs`) | `config/libraries/sepsis/` |
| `sepsis.json` | The hook file: address `/cds-services/sepsis`, which cards to show | `config/hooks/` |
| `SOURCES.md` | Where every number and recommendation comes from | (documentation) |

## The cards

| Card | Shown when | Indicator |
| --- | --- | --- |
| Possible sepsis, HIGH risk | signs of infection and (NEWS2 ≥ 7, or NEWS2 5–6 with a 3-point parameter, or NEWS2 5–6 with lactate over 2) | `critical` |
| Possible sepsis, moderate risk | signs of infection and NEWS2 5–6, otherwise | `warning` |
| Incomplete vital signs | a reading is missing and no sepsis card applies | `warning` |

No card means: NEWS2 below 5, or no signs of infection. The C safety check still raises its own alarm for
any deterioration. This service only adds sepsis-specific advice.

## Install

From the `bedside-cds` folder (adjust the CQL Services path):

    CQLS=../CQL_Services/AHRQ-CDS-Connect-CQL-SERVICES
    mkdir -p $CQLS/config/libraries/sepsis
    cp cql/sepsis/BedsideSepsisFHIRv401.cql cql/sepsis/BedsideSepsisFHIRv401.json $CQLS/config/libraries/sepsis/
    cp cql/sepsis/sepsis.json $CQLS/config/hooks/

Restart CQL Services. The startup list must show `BedsideSepsisFHIRv401:1.0.0` and the hook `sepsis`.

If you change the `.cql`, compile again with `node path/to/cql-compiler/cql2json.mjs cql/sepsis/BedsideSepsisFHIRv401.cql`
and copy the new `.json` over.

## Test

All test patients at once (from the `bedside-cds` folder, CQL Services running):

    node tools/run-cql-tests.mjs --out results/cql-test-results.md

Expected: `15 of 15 patients passed`. The results file has the full card text for each patient.

One patient by hand (from the CQL Services folder):

    node client hooks-call -e http://localhost:3000/cds-services/sepsis -m ../bedside-cds/patients/john/records.json

With the monitor:

    ./build/mac/gateway --service sepsis
    ./build/mac/monitor --fast

Expected: at 09:37, `Guidance: [critical] Possible sepsis, HIGH risk: NEWS2 8: ...`

## Test patients

| Patient | Situation | Expected |
| --- | --- | --- |
| maria | Healthy, NEWS2 0 | no card |
| sam | Mild fever only, NEWS2 2 | no card |
| leo | Deteriorating (NEWS2 6) without infection signs | no card (the C alarm covers it) |
| john | Pneumonia, diabetes, metoprolol, NEWS2 8 | HIGH: diabetes + beta-blocker lines |
| peter | Pneumonia on oxygen 2 L/min, NEWS2 7 | HIGH: oxygen points counted |
| grace | Urinary infection, 82, confused, BP 85, lactate 4.6, NEWS2 13 | HIGH: shock, lactate, age lines |
| rosa | Cellulitis + heart failure, metoprolol, NEWS2 5 | moderate: heart failure fluid line |
| ahmed | Fever, GCS sensor missing, NEWS2 ≥ 6 | moderate, "Missing: consciousness (GCS)" |
| nadia | Fever, SpO2 sensor missing, NEWS2 2 | incomplete vital signs card |
| omar | NEWS2 6, temperature probe missing | incomplete vital signs card |
| elena | Fever, breathing 26 (a single 3-point reading), NEWS2 5 | HIGH (single red parameter rule) |
| victor | Fever, NEWS2 5, lactate 2.8 | HIGH (lactate over 2 rule) |
| hana | Urinary infection in record, no fever, NEWS2 7 | HIGH, card must not mention fever |
| frank | Age 79, temperature 35.0 (low, 3 points), NEWS2 7 | HIGH: low temperature + age lines |
| lily | Temperature sent in Fahrenheit (wrong unit), NEWS2 5 | incomplete vital signs card (wrong unit never misread) |

Each patient folder has `records.json` (the request), `vitals.csv` (their vital-sign story for the
monitor, last row = the alarm moment) and `expected.json` (what the test checks).

## Notes for the C side

- The C safety check also uses NEWS2 now, so the alarm line and the card show the same score.
- The gateway asks this service when a patient's alarm starts (NEWS2 5+) and again if it goes up to HIGH,
  sending that patient's `records.json` with the live readings in place of the stored ones.
- The gateway shows only the **first** card. Cards come in this order: high, moderate, incomplete, and at
  most one appears per patient, so that's fine.
