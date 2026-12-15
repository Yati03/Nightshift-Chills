# CQL test results

Run: 2026-12-15T00:43:41.378Z against http://127.0.0.1:3000

| Patient | Situation | Result | Cards returned |
| --- | --- | --- | --- |
| ahmed | Fever, GCS sensor not reporting. NEWS2 at least 6 from the other readings: MODERATE risk, card lists the missing reading. | PASS | [warning] Possible sepsis, moderate risk: NEWS2 6 (minimum: some readings missing) |
| elena | Fever with very fast breathing (26/min = a single 3-point reading). NEWS2 5 (RR 3, pulse 1, temp 1): HIGH risk because one parameter scores 3, even though the total is only 5. | PASS | [critical] Possible sepsis, HIGH risk: NEWS2 5 |
| frank | Age 79, temperature 35.0 C (low, a 3-point reading). NEWS2 7 (RR 2, BP 1, pulse 1, temp 3): HIGH risk. Low temperature counts as a sign of infection; age line expected. | PASS | [critical] Possible sepsis, HIGH risk: NEWS2 7 |
| grace | Urinary infection, age 82, confused, low blood pressure, lactate 4.6. NEWS2 13: HIGH risk with possible septic shock. | PASS | [critical] Possible sepsis, HIGH risk: NEWS2 13 |
| hana | Known urinary infection but NO fever (37.4 C). NEWS2 7 (RR 2, SpO2 2, BP 1, pulse 2): HIGH risk. The infection comes from the record alone, so the card must not mention fever. | PASS | [critical] Possible sepsis, HIGH risk: NEWS2 7 |
| john | Pneumonia, type 2 diabetes, on metoprolol. NEWS2 8 (RR 2, SpO2 2, BP 2, pulse 1, temp 1): HIGH risk. Pulse only 96 because of the beta-blocker. | PASS | [critical] Possible sepsis, HIGH risk: NEWS2 8 |
| leo | Deteriorating without infection signs (e.g. bleeding after surgery). NEWS2 6, but no fever and no infection in record: the sepsis rule stays silent (the C alarm still fires). | PASS | no card |
| lily | Temperature recorded in Fahrenheit (101.8 F) instead of Celsius. The rule must not misread it, so it counts as missing: NEWS2 5 from the other readings, no infection signs can be confirmed, so an 'incomplete vital signs' card asks for the temperature. (vitals.csv shows '-' because the monitor only sends Celsius.) | PASS | [warning] Incomplete vital signs: temperature missing |
| maria | Healthy, normal vital signs. NEWS2 0, no infection signs. | PASS | no card |
| nadia | Fever, oxygen sensor not reporting. NEWS2 only 2 from the readings present: no sepsis card, but an 'incomplete vital signs' card so it is not silently treated as fine. | PASS | [warning] Incomplete vital signs: oxygen saturation missing |
| omar | Deteriorating (NEWS2 6) with the temperature probe not reporting, no infection in record. No sepsis card can be decided, so an 'incomplete vital signs' card says temperature is missing (a missing temperature could hide a fever). | PASS | [warning] Incomplete vital signs: temperature missing |
| peter | Pneumonia, on oxygen 2 L/min. NEWS2 7 (RR 2, SpO2 1, oxygen 2, pulse 1, temp 1): HIGH risk. Tests the oxygen points. | PASS | [critical] Possible sepsis, HIGH risk: NEWS2 7 |
| rosa | Cellulitis with heart failure, on metoprolol. NEWS2 5 (RR 2, BP 1, pulse 1, temp 1), no red score, lactate 1.4: MODERATE risk, with heart failure fluid caution. | PASS | [warning] Possible sepsis, moderate risk: NEWS2 5 |
| sam | Mild fever only. NEWS2 2 (pulse 1, temperature 1): below 5, so no sepsis card. | PASS | no card |
| victor | Fever, NEWS2 5 with no 3-point reading, but lactate 2.8 mmol/L. HIGH risk because lactate over 2 means poor circulation (NICE). | PASS | [critical] Possible sepsis, HIGH risk: NEWS2 5 |

**15 of 15 patients passed.**

## Full card text

### ahmed

- **[warning] Possible sepsis, moderate risk: NEWS2 6 (minimum: some readings missing)**
  Breathing 22/min, SpO2 95% (assumed room air), systolic 105 mmHg, pulse 105/min, temperature 38.4 C, consciousness not recorded. Signs of possible infection: fever. Moderate risk (NICE NG253): venous blood gas with lactate, plus blood cultures; clinician review of the patient and lactate within 1 hour; look for the source of infection; if sepsis is still likely, antibiotics within 3 hours (SSC 2021); recalculate NEWS2 every hour. Missing: consciousness (GCS). Screening aid only (prototype): clinical judgement comes first.

### elena

- **[critical] Possible sepsis, HIGH risk: NEWS2 5**
  Breathing 26/min, SpO2 96% (assumed room air), systolic 115 mmHg, pulse 95/min, temperature 38.4 C, alert. Signs of possible infection: fever. High risk (NICE NG253): urgent assessment by a clinician skilled in acute care; venous blood gas with lactate, plus blood cultures; IV antibiotics within 1 hour; IV fluid bolus within 1 hour unless contraindicated (250 ml over 10-15 min, reassess after each, senior advice if no improvement after 1,000 ml); recalculate NEWS2 every 30 minutes. Screening aid only (prototype): clinical judgement comes first.

### frank

- **[critical] Possible sepsis, HIGH risk: NEWS2 7**
  Breathing 21/min, SpO2 96% (assumed room air), systolic 108 mmHg, pulse 96/min, temperature 35 C, alert. Signs of possible infection: low temperature. High risk (NICE NG253): urgent assessment by a clinician skilled in acute care; venous blood gas with lactate, plus blood cultures; IV antibiotics within 1 hour; IV fluid bolus within 1 hour unless contraindicated (250 ml over 10-15 min, reassess after each, senior advice if no improvement after 1,000 ml); recalculate NEWS2 every 30 minutes. Age 79: age 75 or over increases sepsis risk (NICE NG253). Screening aid only (prototype): clinical judgement comes first.

### grace

- **[critical] Possible sepsis, HIGH risk: NEWS2 13**
  Breathing 26/min, SpO2 95% (assumed room air), systolic 85 mmHg, pulse 118/min, temperature 35.8 C, new confusion (GCS 13). Signs of possible infection: low temperature, infection in the record. High risk (NICE NG253): urgent assessment by a clinician skilled in acute care; venous blood gas with lactate, plus blood cultures; IV antibiotics within 1 hour; IV fluid bolus within 1 hour unless contraindicated (250 ml over 10-15 min, reassess after each, senior advice if no improvement after 1,000 ml); recalculate NEWS2 every 30 minutes. Lactate 4.6 mmol/L is over 2: treat as high risk (NICE NG253). Systolic 90 or below: possible septic shock. If vasopressors are needed, initial MAP target 65 mmHg (SSC 2021). Age 82: age 75 or over increases sepsis risk (NICE NG253). Screening aid only (prototype): clinical judgement comes first.

### hana

- **[critical] Possible sepsis, HIGH risk: NEWS2 7**
  Breathing 23/min, SpO2 93% (assumed room air), systolic 104 mmHg, pulse 112/min, temperature 37.4 C, alert. Signs of possible infection: infection in the record. High risk (NICE NG253): urgent assessment by a clinician skilled in acute care; venous blood gas with lactate, plus blood cultures; IV antibiotics within 1 hour; IV fluid bolus within 1 hour unless contraindicated (250 ml over 10-15 min, reassess after each, senior advice if no improvement after 1,000 ml); recalculate NEWS2 every 30 minutes. Screening aid only (prototype): clinical judgement comes first.

### john

- **[critical] Possible sepsis, HIGH risk: NEWS2 8**
  Breathing 24/min, SpO2 93% (assumed room air), systolic 98 mmHg, pulse 96/min, temperature 38.7 C, alert. Signs of possible infection: fever, infection in the record. High risk (NICE NG253): urgent assessment by a clinician skilled in acute care; venous blood gas with lactate, plus blood cultures; IV antibiotics within 1 hour; IV fluid bolus within 1 hour unless contraindicated (250 ml over 10-15 min, reassess after each, senior advice if no improvement after 1,000 ml); recalculate NEWS2 every 30 minutes. Type 2 diabetes: a chronic condition, which NICE lists as a sepsis risk factor. On a beta-blocker (metoprolol): the pulse may not rise as expected, so its score may understate how unwell the patient is. Screening aid only (prototype): clinical judgement comes first.

### leo

No card.

### lily

- **[warning] Incomplete vital signs: temperature missing**
  NEWS2 from the readings present is 5, but the missing readings could raise it. Measure them now before ruling out sepsis or deterioration. Screening aid only (prototype): clinical judgement comes first.

### maria

No card.

### nadia

- **[warning] Incomplete vital signs: oxygen saturation missing**
  NEWS2 from the readings present is 2, but the missing readings could raise it. Measure them now before ruling out sepsis or deterioration. Screening aid only (prototype): clinical judgement comes first.

### omar

- **[warning] Incomplete vital signs: temperature missing**
  NEWS2 from the readings present is 6, but the missing readings could raise it. Measure them now before ruling out sepsis or deterioration. Screening aid only (prototype): clinical judgement comes first.

### peter

- **[critical] Possible sepsis, HIGH risk: NEWS2 7**
  Breathing 23/min, SpO2 94% on oxygen, systolic 112 mmHg, pulse 104/min, temperature 38.2 C, alert. Signs of possible infection: fever, infection in the record. High risk (NICE NG253): urgent assessment by a clinician skilled in acute care; venous blood gas with lactate, plus blood cultures; IV antibiotics within 1 hour; IV fluid bolus within 1 hour unless contraindicated (250 ml over 10-15 min, reassess after each, senior advice if no improvement after 1,000 ml); recalculate NEWS2 every 30 minutes. Screening aid only (prototype): clinical judgement comes first.

### rosa

- **[warning] Possible sepsis, moderate risk: NEWS2 5**
  Breathing 21/min, SpO2 96% (assumed room air), systolic 104 mmHg, pulse 100/min, temperature 38.6 C, alert. Signs of possible infection: fever, infection in the record. Moderate risk (NICE NG253): venous blood gas with lactate, plus blood cultures; clinician review of the patient and lactate within 1 hour; look for the source of infection; if sepsis is still likely, antibiotics within 3 hours (SSC 2021); recalculate NEWS2 every hour. On a beta-blocker (metoprolol): the pulse may not rise as expected, so its score may understate how unwell the patient is. Heart failure: NEWS2 can be less accurate in heart disease (NICE); give fluids in small boluses and check for fluid overload after each. Screening aid only (prototype): clinical judgement comes first.

### sam

No card.

### victor

- **[critical] Possible sepsis, HIGH risk: NEWS2 5**
  Breathing 21/min, SpO2 95% (assumed room air), systolic 112 mmHg, pulse 104/min, temperature 38.3 C, alert. Signs of possible infection: fever. High risk (NICE NG253): urgent assessment by a clinician skilled in acute care; venous blood gas with lactate, plus blood cultures; IV antibiotics within 1 hour; IV fluid bolus within 1 hour unless contraindicated (250 ml over 10-15 min, reassess after each, senior advice if no improvement after 1,000 ml); recalculate NEWS2 every 30 minutes. Lactate 2.8 mmol/L is over 2: treat as high risk (NICE NG253). Screening aid only (prototype): clinical judgement comes first.
