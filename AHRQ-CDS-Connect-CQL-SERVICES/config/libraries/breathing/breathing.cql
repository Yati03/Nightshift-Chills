library FastBreathingCheck version '1.0.0'       // name + version (the hook file refers to these)

using FHIR version '4.0.1'                        // the patient data is FHIR R4
include FHIRHelpers version '4.0.1' called FHIRHelpers   // standard helper, always include it

codesystem "LOINC": 'http://loinc.org'            // which code list
code "Respiratory rate": '9279-1' from "LOINC"    // the exact code to look for

context Patient                                   // everything below is about one patient

define "Breathing":                               // find the reading, take its number + unit
  FHIRHelpers.ToQuantity(First([Observation: "Respiratory rate"]).value as FHIR.Quantity)

define "TooFast":                                 // true / false
  "Breathing" >= 22 '/min'

define "Message":                                 // text for the card
  'Breathing is ' + ToString("Breathing".value) + ' per minute + Yann and Nizar gay af'