# Sources for the sepsis rule

Every number and recommendation in `BedsideSepsisFHIRv401.cql` is listed here with where it comes from.
Recommendations are paraphrased, not copied. Items marked **design choice** are ours, not from a guideline.

> Prototype for a hackathon. Not a medical device, not clinically validated, not certified.
> Scope matches NICE NG253: adults (16+), not pregnant, acute hospital setting.

## The sources

| Short name | Full reference | Link |
| --- | --- | --- |
| RCP NEWS2 | Royal College of Physicians. *National Early Warning Score (NEWS) 2: Standardising the assessment of acute-illness severity in the NHS.* Updated report of a working party, December 2017. | [Report (PDF)](https://www.rcp.ac.uk/media/a4ibkkbf/news2-final-report_0_0.pdf), [resource page](https://www.rcp.ac.uk/resources/national-early-warning-score-news-2/) |
| NICE NG253 | National Institute for Health and Care Excellence. *Suspected sepsis in people aged 16 or over: recognition, assessment and early management* (NG253). | [Guideline](https://www.nice.org.uk/guidance/ng253), [Managing suspected sepsis](https://www.nice.org.uk/guidance/ng253/chapter/managing-suspected-sepsis), [Could this be sepsis](https://www.nice.org.uk/guidance/ng253/chapter/Could-this-be-sepsis), [NEWS2 recalculation intervals](https://nice.org.uk/guidance/NG51/chapter/over-16s-not-pregnant-or-recently-pregnant-evaluating-risk-and-managing-suspected-sepsis) |
| SSC 2021 | Evans L, Rhodes A, Alhazzani W, et al. *Surviving Sepsis Campaign: international guidelines for management of sepsis and septic shock 2021.* Crit Care Med. 2021;49(11):e1063-e1143. | [SCCM summary of recommendations](https://sccm.org/sepsisguidelines) |
| Sepsis-3 | Singer M, Deutschman CS, Seymour CW, et al. *The Third International Consensus Definitions for Sepsis and Septic Shock (Sepsis-3).* JAMA. 2016;315(8):801-810. | [PubMed](https://pubmed.ncbi.nlm.nih.gov/26903338/), [full text](https://pmc.ncbi.nlm.nih.gov/articles/4968574) |

## Traceability: rule element → source

### NEWS2 score (rule section 2)

| Element | Value in the rule | Source |
| --- | --- | --- |
| Respiration rate points | ≤8 → 3, 9–11 → 1, 12–20 → 0, 21–24 → 2, ≥25 → 3 | RCP NEWS2, Chart 1 |
| SpO2 points (scale 1) | ≤91 → 3, 92–93 → 2, 94–95 → 1, ≥96 → 0 | RCP NEWS2, Chart 1 |
| Supplemental oxygen | on oxygen → 2, air → 0 | RCP NEWS2, Chart 1 |
| Systolic BP points | ≤90 → 3, 91–100 → 2, 101–110 → 1, 111–219 → 0, ≥220 → 3 | RCP NEWS2, Chart 1 |
| Pulse points | ≤40 → 3, 41–50 → 1, 51–90 → 0, 91–110 → 1, 111–130 → 2, ≥131 → 3 | RCP NEWS2, Chart 1 |
| Temperature points | ≤35.0 → 3, 35.1–36.0 → 1, 36.1–38.0 → 0, 38.1–39.0 → 1, ≥39.1 → 2 | RCP NEWS2, Chart 1 |
| Consciousness | new confusion → 3, alert → 0 | RCP NEWS2 (ACVPU) |
| GCS below 15 counts as new confusion | `GCS < 15` → 3 points | RCP NEWS2: an acute fall in GCS is part of new confusion, and confusion is treated as new until confirmed otherwise. **Design choice:** using GCS as the input, because the monitor reports GCS, not ACVPU. |
| SpO2 scale 2 (target 88–92%) | **Not implemented** | RCP NEWS2: only for confirmed hypercapnic respiratory failure, decided and recorded by a clinician. Out of scope for the sepsis rule. |
| Oxygen data missing → room air | assume air, say so on the card | **Design choice.** |

### When the rule "thinks sepsis" (sections 3–4)

| Element | Value in the rule | Source |
| --- | --- | --- |
| Consider sepsis at NEWS2 ≥ 5 with signs of infection | card only when `InfectionSigns` and NEWS2 ≥ 5 | RCP NEWS2: consider sepsis in anyone with known or suspected infection when the score is 5 or more ("think sepsis"). |
| Signs of possible infection: temperature | above 38.0 °C or below 36.0 °C | Sepsis-3 paper, Box 1 (SIRS temperature criteria). **Design choice:** using temperature as a device-measurable proxy for "signs of infection". |
| Signs of possible infection: record | active pneumonia, urinary tract infection or cellulitis | **Design choice** (demo list of SNOMED codes). A real rule would use a full infection value set. |
| High risk | NEWS2 ≥ 7 | NICE NG253 |
| High risk | NEWS2 5–6 with a single 3-point parameter | NICE NG253 (a single parameter scoring 3 whose likely cause is the infection). **Simplification:** we can't judge "likely cause", so any red parameter counts. |
| High risk | NEWS2 5–6 with lactate over 2 mmol/L | NICE NG253 1.8.20: evidence of hypoperfusion (lactate over 2 mmol/L) → treat as high risk |
| Moderate risk | NEWS2 5–6, none of the above | NICE NG253 |
| Why not qSOFA | NEWS2 used instead | SSC 2021: recommends against qSOFA as a single screening tool compared with SIRS, NEWS or MEWS. |

### Card text: actions (section 6)

| Text on the card | Source |
| --- | --- |
| High risk: urgent assessment by a clinician skilled in acute care | NICE NG253 1.8.2 |
| Venous blood gas with lactate, plus blood cultures | NICE NG253 1.8.2 / 1.8.16 (venous blood test including lactate and blood culture) |
| High risk: IV antibiotics within 1 hour | NICE NG253 1.8.3. Consistent with SSC 2021 (possible shock or high likelihood of sepsis: ideally within 1 hour). |
| IV fluid bolus within 1 hour unless contraindicated | NICE NG253 1.8.4 |
| 250 ml over 10–15 min, reassess after each, senior advice after 1,000 ml | NICE NG253 1.8.6–1.8.9 |
| Recalculate NEWS2 every 30 min (high) / every hour (moderate) | NICE (recalculation intervals, in line with the 2022 AoMRC statement) |
| Moderate: clinician review of patient and lactate within 1 hour; look for the source | NICE NG253 (moderate risk) |
| Moderate: if sepsis still likely, antibiotics within 3 hours | SSC 2021 (possible sepsis without shock) |
| Lactate over 2: treat as high risk | NICE NG253 1.8.20 |
| Systolic ≤ 90: possible septic shock | **Design choice** (the NEWS2 red band for systolic BP) |
| If vasopressors needed, initial MAP target 65 mmHg | SSC 2021 |
| Age 75 or over increases risk | NICE NG253 (factors that increase risk of sepsis) |
| Type 2 diabetes as a risk factor | NICE NG253 lists "multimorbidities or severe chronic conditions"; **it does not name diabetes**, so the card calls it a chronic condition. |
| Heart failure: NEWS2 can be less accurate in heart disease; small fluid boluses, check for overload after each | NICE NG253 (NEWS2 less accurate in heart or lung disease; reassess after each bolus). **Note:** NICE gives no separate heart-failure volume. |
| Beta-blocker: pulse may not rise as expected | **Weaker source:** nursing trade article, [Relias Media, "Beta blockers may mask symptoms in septic elders"](https://reliasmedia.com/articles/19497-beta-blockers-may-mask-symptoms-in-septic-elders). Widely taught, but have a clinician confirm. |
| "Screening aid only, clinical judgement first" | NICE NG253: NEWS2 supports clinical decision making, it doesn't replace clinical judgement. |

### Safety design choices (ours)

| Behaviour | Why |
| --- | --- |
| A reading in an unexpected unit counts as missing | A wrong unit (e.g. °F) must never be misread as a normal value. |
| Missing readings make the score a "minimum" and are listed on the card | A missing sensor must never look normal. |
| "Incomplete vital signs" card whenever readings are missing and no sepsis card is shown | Missing data must never be silent (a missing temperature could hide a fever). |
| Only the latest reading of each vital sign is used | The gateway sends one current reading. Older readings in the record are ignored. |

## Codes used

| What | System | Code |
| --- | --- | --- |
| Respiratory rate | LOINC | 9279-1 |
| SpO2 (pulse oximetry / arterial) | LOINC | 59408-5 / 2708-6 |
| Systolic blood pressure | LOINC | 8480-6 |
| Heart rate | LOINC | 8867-4 |
| Glasgow coma score total | LOINC | 9269-2 |
| Body temperature | LOINC | 8310-5 |
| Inhaled oxygen flow rate | LOINC | 3151-8 |
| Lactate | LOINC | 2524-7 |
| Pneumonia | SNOMED CT | 233604007 |
| Urinary tract infection | SNOMED CT | 68566005 |
| Cellulitis | SNOMED CT | 128045006 |
| Heart failure | SNOMED CT | 84114007 |
| Type 2 diabetes | SNOMED CT | 44054006 |
| Metoprolol tartrate 25 mg tablet | RxNorm | 866924 |

Expected units (UCUM): `/min`, `%`, `mm[Hg]`, `{score}`, `Cel`, `L/min`, `mmol/L`.

## Not used, on purpose

- **ESC heart failure guidelines:** the ESC does not allow its guideline content in software or algorithms without permission.
- **qSOFA as the trigger:** see SSC 2021 above.
