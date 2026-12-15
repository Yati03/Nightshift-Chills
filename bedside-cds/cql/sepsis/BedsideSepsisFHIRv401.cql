// BedsideSepsisFHIRv401.cql
//
// Asked by the bedside gateway when its alarm starts. Combines the live vital
// signs with the patient's record and returns sepsis guidance as CDS Hooks cards.
//
// How it decides (every number is traced to its source in SOURCES.md):
//   1. NEWS2 score from the vital signs (Royal College of Physicians, 2017).
//   2. Signs of possible infection: fever or low temperature (the Sepsis-3
//      paper's SIRS temperature limits), or an infection already in the record.
//   3. "Think sepsis" when NEWS2 is 5 or more with signs of infection (RCP).
//      Risk level and actions follow NICE NG253 (acute hospital, age 16+);
//      antibiotic timing and MAP target also match Surviving Sepsis Campaign 2021.
//
// PROTOTYPE for a hackathon: not a medical device, not clinically validated.
// Adults only, not for pregnancy (NICE NG253 scope). SpO2 scale 2 not handled.

library BedsideSepsisFHIRv401 version '1.0.0'

using FHIR version '4.0.1'

include FHIRHelpers version '4.0.1' called FHIRHelpers

codesystem "LOINC": 'http://loinc.org'
codesystem "SNOMED-CT": 'http://snomed.info/sct'
codesystem "RxNorm": 'http://www.nlm.nih.gov/research/umls/rxnorm'
codesystem "CONDCLINICAL": 'http://terminology.hl7.org/CodeSystem/condition-clinical'

// ---- Vital signs and labs (LOINC) -----------------------------------------
code "Respiratory rate": '9279-1' from "LOINC"
code "SpO2 by pulse oximetry": '59408-5' from "LOINC"
code "SpO2 arterial": '2708-6' from "LOINC"
code "Systolic blood pressure": '8480-6' from "LOINC"
code "Heart rate": '8867-4' from "LOINC"
code "Glasgow coma score total": '9269-2' from "LOINC"
code "Body temperature": '8310-5' from "LOINC"
code "Inhaled oxygen flow rate": '3151-8' from "LOINC"
code "Lactate": '2524-7' from "LOINC"

// ---- Conditions (SNOMED CT) -----------------------------------------------
code "Pneumonia": '233604007' from "SNOMED-CT"
code "Urinary tract infection": '68566005' from "SNOMED-CT"
code "Cellulitis": '128045006' from "SNOMED-CT"
code "Heart failure": '84114007' from "SNOMED-CT"
code "Diabetes mellitus type 2": '44054006' from "SNOMED-CT"

// ---- Medications (RxNorm). Demo list: a real rule would use a full beta-blocker value set.
code "Metoprolol tartrate 25 MG oral tablet": '866924' from "RxNorm"

code "Active": 'active' from "CONDCLINICAL"

context Patient

// ===========================================================================
// 1. Readings
// ===========================================================================

// The most recent usable Observation in a list.
define function "Latest"(obs List<FHIR.Observation>):
  Last(obs O
    where O.status.value in { 'final', 'amended', 'corrected' }
    sort by FHIRHelpers.ToDateTime(effective as FHIR.dateTime))

// Its number, but only if it is in the expected UCUM unit. A reading in any
// other unit counts as missing, so a wrong unit can never be misread as normal.
define function "Num"(o FHIR.Observation, ucum System.String):
  if (o.value as FHIR.Quantity).code.value = ucum
    then (o.value as FHIR.Quantity).value.value
  else null

define "RR": "Num"("Latest"([Observation: "Respiratory rate"]), '/min')
define "SpO2": "Num"("Latest"([Observation: "SpO2 by pulse oximetry"] union [Observation: "SpO2 arterial"]), '%')
define "Systolic": "Num"("Latest"([Observation: "Systolic blood pressure"]), 'mm[Hg]')
define "Pulse": "Num"("Latest"([Observation: "Heart rate"]), '/min')
define "GCS": "Num"("Latest"([Observation: "Glasgow coma score total"]), '{score}')
define "Temp": "Num"("Latest"([Observation: "Body temperature"]), 'Cel')
define "OxygenFlow": "Num"("Latest"([Observation: "Inhaled oxygen flow rate"]), 'L/min')
define "LactateValue": "Num"("Latest"([Observation: "Lactate"]), 'mmol/L')

// ===========================================================================
// 2. NEWS2 (Royal College of Physicians 2017, Chart 1; SpO2 scale 1)
//    Each sub-score is null when its reading is missing.
// ===========================================================================

define "RRScore":
  case
    when "RR" is null then null
    when "RR" <= 8 then 3
    when "RR" <= 11 then 1
    when "RR" <= 20 then 0
    when "RR" <= 24 then 2
    else 3
  end

define "SpO2Score":
  case
    when "SpO2" is null then null
    when "SpO2" <= 91 then 3
    when "SpO2" <= 93 then 2
    when "SpO2" <= 95 then 1
    else 0
  end

// No oxygen data: assume room air (stated on the card).
define "OnOxygen": Coalesce("OxygenFlow" > 0, false)
define "OxygenScore": if "OnOxygen" then 2 else 0

define "SystolicScore":
  case
    when "Systolic" is null then null
    when "Systolic" <= 90 then 3
    when "Systolic" <= 100 then 2
    when "Systolic" <= 110 then 1
    when "Systolic" <= 219 then 0
    else 3
  end

define "PulseScore":
  case
    when "Pulse" is null then null
    when "Pulse" <= 40 then 3
    when "Pulse" <= 50 then 1
    when "Pulse" <= 90 then 0
    when "Pulse" <= 110 then 1
    when "Pulse" <= 130 then 2
    else 3
  end

// NEWS2 uses ACVPU. An acute fall in GCS counts as new confusion (3 points),
// and confusion is treated as new until confirmed otherwise (RCP).
define "NewConfusion": "GCS" < 15

define "ConsciousnessScore":
  case
    when "GCS" is null then null
    when "NewConfusion" then 3
    else 0
  end

define "TempScore":
  case
    when "Temp" is null then null
    when "Temp" <= 35.0 then 3
    when "Temp" <= 36.0 then 1
    when "Temp" <= 38.0 then 0
    when "Temp" <= 39.0 then 1
    else 2
  end

define "SubScores":
  { "RRScore", "SpO2Score", "OxygenScore", "SystolicScore", "PulseScore", "ConsciousnessScore", "TempScore" }

// With missing readings this is a MINIMUM: the real score can only be higher.
// Sum skips nulls by itself. (Careful: filtering the list with "where" first
// would drop duplicate values, because CQL queries return distinct results,
// and 2 + 2 + 2 would wrongly count as 2.)
define "NEWS2": Sum("SubScores")

define "AnyRedScore": exists ("SubScores" S where S = 3)

define "MissingReadings":
  ({
    if "RR" is null then 'breathing rate' else null,
    if "SpO2" is null then 'oxygen saturation' else null,
    if "Systolic" is null then 'blood pressure' else null,
    if "Pulse" is null then 'pulse' else null,
    if "GCS" is null then 'consciousness (GCS)' else null,
    if "Temp" is null then 'temperature' else null
  }) M where M is not null

define "HasMissingReadings": exists "MissingReadings"

// ===========================================================================
// 3. Signs of possible infection
// ===========================================================================

define "ActiveConditions":
  [Condition] C where C.clinicalStatus ~ "Active"

define "InfectionInRecord":
  "ActiveConditions" C
    where C.code ~ "Pneumonia" or C.code ~ "Urinary tract infection" or C.code ~ "Cellulitis"

define "Fever": "Temp" > 38.0
define "LowTemperature": "Temp" < 36.0

define "InfectionSigns":
  Coalesce("Fever", false) or Coalesce("LowTemperature", false) or exists "InfectionInRecord"

// ===========================================================================
// 4. Risk level (NICE NG253, acute hospital setting)
// ===========================================================================

define "LactateOver2": Coalesce("LactateValue" > 2, false)
define "Hypotension": Coalesce("Systolic" <= 90, false)

// NEWS2 7+; or 5-6 with a single red (3-point) parameter; or 5-6 with lactate over 2.
define "HighRisk":
  "InfectionSigns" and (
    "NEWS2" >= 7
    or ("NEWS2" >= 5 and "AnyRedScore")
    or ("NEWS2" >= 5 and "LactateOver2")
  )

define "ModerateRisk":
  "InfectionSigns" and "NEWS2" >= 5 and not "HighRisk"

// Readings are missing and no sepsis card is shown: the missing readings could
// change the answer (a missing temperature can even hide a fever), so say so
// instead of staying silent. When a sepsis card IS shown, it lists them itself.
define "IncompleteData":
  "HasMissingReadings" and not ("HighRisk" or "ModerateRisk")

// ===========================================================================
// 5. Things in the record that change the advice
// ===========================================================================

define "Age": AgeInYears()

define "HasHeartFailure": exists ("ActiveConditions" C where C.code ~ "Heart failure")
define "HasDiabetes": exists ("ActiveConditions" C where C.code ~ "Diabetes mellitus type 2")

define "OnBetaBlocker":
  exists ([MedicationRequest] M
    where M.status.value = 'active'
      and FHIRHelpers.ToConcept(M.medication as FHIR.CodeableConcept) ~ "Metoprolol tartrate 25 MG oral tablet")

// ===========================================================================
// 6. Card text
// ===========================================================================

define function "Show"(d System.Decimal): Coalesce(ToString(d), '?')

define "ScoreText":
  'NEWS2 ' + ToString("NEWS2")
    + (if "HasMissingReadings" then ' (minimum: some readings missing)' else '')

define "ReadingsText":
  'Breathing ' + "Show"("RR") + '/min, SpO2 ' + "Show"("SpO2") + '%'
    + (if "OnOxygen" then ' on oxygen' else ' (assumed room air)')
    + ', systolic ' + "Show"("Systolic") + ' mmHg, pulse ' + "Show"("Pulse")
    + '/min, temperature ' + "Show"("Temp") + ' C, '
    + (if "GCS" is null then 'consciousness not recorded'
       else if "NewConfusion" then 'new confusion (GCS ' + "Show"("GCS") + ')'
       else 'alert') + '.'

define "InfectionText":
  'Signs of possible infection: '
    + Combine({
        if Coalesce("Fever", false) then 'fever' else null,
        if Coalesce("LowTemperature", false) then 'low temperature' else null,
        if exists "InfectionInRecord" then 'infection in the record' else null
      }, ', ') + '.'

define "HighActions":
  'High risk (NICE NG253): urgent assessment by a clinician skilled in acute care; '
    + 'venous blood gas with lactate, plus blood cultures; '
    + 'IV antibiotics within 1 hour; '
    + 'IV fluid bolus within 1 hour unless contraindicated (250 ml over 10-15 min, reassess after each, '
    + 'senior advice if no improvement after 1,000 ml); recalculate NEWS2 every 30 minutes.'

define "ModerateActions":
  'Moderate risk (NICE NG253): venous blood gas with lactate, plus blood cultures; '
    + 'clinician review of the patient and lactate within 1 hour; look for the source of infection; '
    + 'if sepsis is still likely, antibiotics within 3 hours (SSC 2021); recalculate NEWS2 every hour.'

define "ExtraLines":
  Combine({
    if "LactateOver2"
      then 'Lactate ' + "Show"("LactateValue") + ' mmol/L is over 2: treat as high risk (NICE NG253).'
      else null,
    if "Hypotension"
      then 'Systolic 90 or below: possible septic shock. If vasopressors are needed, initial MAP target 65 mmHg (SSC 2021).'
      else null,
    if "Age" >= 75 then 'Age ' + ToString("Age") + ': age 75 or over increases sepsis risk (NICE NG253).' else null,
    if "HasDiabetes" then 'Type 2 diabetes: a chronic condition, which NICE lists as a sepsis risk factor.' else null,
    if "OnBetaBlocker"
      then 'On a beta-blocker (metoprolol): the pulse may not rise as expected, so its score may understate how unwell the patient is.'
      else null,
    if "HasHeartFailure"
      then 'Heart failure: NEWS2 can be less accurate in heart disease (NICE); give fluids in small boluses and check for fluid overload after each.'
      else null
  }, ' ')

define "Footer": 'Screening aid only (prototype): clinical judgement comes first.'

define "HighSummary": 'Possible sepsis, HIGH risk: ' + "ScoreText"
define "ModerateSummary": 'Possible sepsis, moderate risk: ' + "ScoreText"

define "Detail":
  Combine({
    "ReadingsText",
    "InfectionText",
    if "HighRisk" then "HighActions" else "ModerateActions",
    if "ExtraLines" = '' then null else "ExtraLines",
    if "HasMissingReadings" then 'Missing: ' + Combine("MissingReadings", ', ') + '.' else null,
    "Footer"
  }, ' ')

define "IncompleteSummary":
  'Incomplete vital signs: ' + Combine("MissingReadings", ', ') + ' missing'

define "IncompleteDetail":
  'NEWS2 from the readings present is ' + ToString("NEWS2")
    + ', but the missing readings could raise it. Measure them now before ruling out sepsis or deterioration. '
    + "Footer"
