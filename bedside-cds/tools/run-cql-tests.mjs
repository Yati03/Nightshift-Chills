// run-cql-tests.mjs - send every test patient to CQL Services and check the cards.
//
// Usage (CQL Services must be running):
//   node tools/run-cql-tests.mjs                      all patients in ./patients
//   node tools/run-cql-tests.mjs --out results.md     also save a results table (test evidence)
//   node tools/run-cql-tests.mjs --url http://127.0.0.1:3000 --patients ./patients
//
// For each patients/<name>/ folder it reads:
//   records.json   the CDS Hooks request (patient record + vital signs)
//   expected.json  which service to call and which cards should come back
// A test passes when the number of cards, their order, their indicator and the
// expected words in their summary and detail all match, and no word listed in
// detail_not_contains appears.

import { readdirSync, readFileSync, existsSync, writeFileSync } from "node:fs";
import { join } from "node:path";

const args = process.argv.slice(2);
const opt = (name, dflt) => {
  const i = args.indexOf(name);
  return i >= 0 && args[i + 1] ? args[i + 1] : dflt;
};
const baseUrl = opt("--url", "http://127.0.0.1:3000");
const patientsDir = opt("--patients", "patients");
const outFile = opt("--out", null);

const folders = readdirSync(patientsDir, { withFileTypes: true })
  .filter((d) => d.isDirectory() && existsSync(join(patientsDir, d.name, "expected.json")))
  .map((d) => d.name)
  .sort();

if (folders.length === 0) {
  console.error(`No patients with expected.json found in ${patientsDir}`);
  process.exit(2);
}

const rows = [];
let failures = 0;

for (const name of folders) {
  const dir = join(patientsDir, name);
  const expected = JSON.parse(readFileSync(join(dir, "expected.json"), "utf8"));
  const request = readFileSync(join(dir, "records.json"), "utf8");
  const url = `${baseUrl}/cds-services/${expected.service}`;

  const problems = [];
  let cards = [];
  try {
    const res = await fetch(url, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: request,
    });
    const body = await res.text();
    if (res.status !== 200) {
      problems.push(`HTTP ${res.status}: ${body.slice(0, 200)}`);
    } else {
      cards = JSON.parse(body).cards || [];
    }
  } catch (e) {
    problems.push(`request failed (${e.cause?.code || e.message}) - is CQL Services running at ${baseUrl}?`);
  }

  const want = expected.expected_cards;
  if (problems.length === 0) {
    if (cards.length !== want.length) {
      problems.push(`expected ${want.length} card(s), got ${cards.length}`);
    }
    want.forEach((w, i) => {
      const c = cards[i];
      if (!c) return;
      if (c.indicator !== w.indicator) problems.push(`card ${i + 1}: indicator "${c.indicator}", expected "${w.indicator}"`);
      for (const s of w.summary_contains) {
        if (!(c.summary || "").includes(s)) problems.push(`card ${i + 1}: summary lacks "${s}"`);
      }
      for (const s of w.detail_contains) {
        if (!(c.detail || "").includes(s)) problems.push(`card ${i + 1}: detail lacks "${s}"`);
      }
      for (const s of w.detail_not_contains || []) {
        if ((c.detail || "").includes(s)) problems.push(`card ${i + 1}: detail should not contain "${s}"`);
      }
    });
  }

  const ok = problems.length === 0;
  if (!ok) failures++;
  const got = cards.length === 0 ? "no card" : cards.map((c) => `[${c.indicator}] ${c.summary}`).join(" | ");
  rows.push({ name, about: expected.about, ok, got, problems, cards });

  console.log(`${ok ? "PASS" : "FAIL"}  ${name.padEnd(8)} ${got}`);
  for (const p of problems) console.log(`        - ${p}`);
}

console.log(`\n${folders.length - failures} of ${folders.length} patients passed`);

if (outFile) {
  const lines = [
    `# CQL test results`,
    ``,
    `Run: ${new Date().toISOString()} against ${baseUrl}`,
    ``,
    `| Patient | Situation | Result | Cards returned |`,
    `| --- | --- | --- | --- |`,
    ...rows.map((r) => `| ${r.name} | ${r.about} | ${r.ok ? "PASS" : "FAIL: " + r.problems.join("; ")} | ${r.got} |`),
    ``,
    `**${folders.length - failures} of ${folders.length} patients passed.**`,
    ``,
    `## Full card text`,
    ``,
    ...rows.flatMap((r) => [
      `### ${r.name}`,
      ``,
      ...(r.cards.length === 0
        ? ["No card."]
        : r.cards.flatMap((c) => [`- **[${c.indicator}] ${c.summary}**`, `  ${c.detail}`])),
      ``,
    ]),
  ];
  writeFileSync(outFile, lines.join("\n"));
  console.log(`Results written to ${outFile}`);
}

process.exit(failures ? 1 : 0);
