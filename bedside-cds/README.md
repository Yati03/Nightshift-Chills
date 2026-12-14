# Bedside CDS on QNX: monitor, safety layer, gateway

> **Prototype, not a medical device.** The patient is simulated. Not certified.

Small C programs that build and run on a Mac (development) and on QNX 8.0 (the real target).

```
 monitor  --(QNX message / Unix socket on Mac)-->  gateway
 fake vitals                                       1. safety check (qSOFA)  -> reply at once
                                                   2. on a NEW alarm: FHIR request -> CQL Services
                                                      -> card text rides on the next reply
```

| Program | What it does |
| --- | --- |
| `monitor` | Fake bedside monitor. Plays a 45-minute patient story (stable, then sepsis) and shows each answer. |
| `gateway` | Runs the safety check, replies immediately, and asks CQL Services for guidance when the alarm starts. |
| `cqlcall` | Test tool: sends one request to CQL Services and prints the cards. Lets you test the CQL side without the monitor. |
| `test_safety`, `test_cards`, `test_fhir` | Unit tests. |

## Folder layout

```
common/      shared by everything
  vitals.h        the message format (readings, reply)
  transport.*     send / receive / reply: QNX messaging on QNX, Unix socket on Mac
safety/      THE critical part: small, no network, no memory allocation
  safety.*        qSOFA rule + missing-data handling
cds/         talking to CQL Services
  http.*          tiny HTTP client (POST JSON, with timeout)
  fhir.*          readings -> FHIR Observations in a CDS Hooks request
  cards.*         reads the cards out of CQL Services' answer
gateway/
  gateway.c       main loop: receive -> safety check -> reply -> guidance on new alarm
  advice.*        decides what to send to CQL Services and turns the answer into text
monitor/
  monitor.c       the patient story and the screen output
tools/
  cqlcall.c       test tool for the CQL side
tests/       unit tests
Makefile     make mac / make qnx / make test
```

Rule of thumb: **safety/** must never depend on **cds/**. If CQL Services breaks, the alarm still works.

## Build

```sh
make mac        # everything into build/mac/
make test       # all unit tests (45 checks)
make clean
```

## Testing, step by step

Do these in order. Each level only uses things the level before has proven.

### Level 1: unit tests (no server needed)
```sh
make test
```
Expect `17 of 17`, `12 of 12`, `16 of 16 tests passed`. Save the output: it's test evidence for the write-up.

### Level 2: monitor + gateway, no CQL
Terminal 1: `./build/mac/gateway`
Terminal 2: `./build/mac/monitor --fast`

Expect OK until 09:30, WATCH from 09:30, ALARM from 09:36, then a placeholder `Guidance:` line.
Also try `--missing-gcs` (expect `INCOMPLETE DATA` instead of a false OK).

### Level 3: the CQL side alone, with `cqlcall`
Start CQL Services first (`npm start` in its folder). Then, from this folder:

```sh
CQLS=~/path/to/AHRQ-CDS-Connect-CQL-SERVICES

# Test A: does the HTTP code work? Send a saved file as-is.
./build/mac/cqlcall statin-use --file $CQLS/test/examples/hooks/R4/unhealthy_patient.json
#   expect: HTTP status 200, Cards: 1, the statin recommendation
#   (same answer as `node client hooks-call`)

# Test D: does CQL Services accept OUR FHIR? Build it from readings.
./build/mac/cqlcall cond-med-count-r4 --vitals 24,95,15
#   expect: HTTP 200, Detail: "Test has 1 confirmed conditions and 1 MedicationRequests."

# See exactly what we send (save it, read it, or post it with node client):
./build/mac/cqlcall x --vitals 24,95,- --print-request > sick-no-gcs.json
node $CQLS/client hooks-call -e http://localhost:3000/cds-services/cond-med-count-r4 -m sick-no-gcs.json
```
`--vitals` order: `RR,SBP,GCS[,HR,SPO2,TEMP]`, and `-` means missing.

### Level 4: the full chain
Terminal 1 (CQL Services running), Terminal 2:
```sh
# Test C: plumbing with a saved file (statin advice: medically wrong for sepsis, but proves the pipe)
./build/mac/gateway --service statin-use --request-file $CQLS/test/examples/hooks/R4/unhealthy_patient.json

# Test D: request built from the live readings
./build/mac/gateway --service cond-med-count-r4
```
Terminal 3: `./build/mac/monitor --fast`

Expect at 09:37 a `Guidance:` line with the card text. The gateway log shows how long CQL took.

### Level 5: failure tests (these are your safety evidence)
| Test | How | Expect |
| --- | --- | --- |
| CQL Services down | stop CQL Services (or `--port 3999`), run the chain | Alarm still at 09:36. Guidance: "Detailed guidance unavailable. The alarm stands..." |
| CQL Services stuck | `cqlcall ... --timeout-ms 800` against a server that never answers | Gives up after 0.8 s, never freezes |
| Gateway crash | Ctrl+C the gateway mid-run, start it again | Monitor shows `NO CONNECTION TO SAFETY SERVICE`, then recovers by itself |
| Sensor missing | `monitor --missing-gcs` | `INCOMPLETE DATA`, alarm still fires when 2 signs are present |

## When your own sepsis rule exists

Nothing in the C code changes. Use `--service sepsis` (or whatever `id` your hook file has).
Your CQL rule must look readings up by the same LOINC codes `cds/fhir.h` sends:
breathing `9279-1`, systolic `8480-6`, GCS `9269-2`, heart rate `8867-4`, SpO2 `59408-5`, temperature `8310-5`.
The simulated patient is a 69-year-old man with type 2 diabetes on metoprolol (a beta-blocker),
so your rule has something to reason about.

## On QNX (your friend, in Ubuntu/WSL)

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx
scp build/qnx/* root@<QNX-IP>:/data/
```
On QNX: run the three tests first, then `/data/gateway --service ... &` and `/data/monitor --fast`.
CQL Services runs inside QNX too, so the gateway still talks to `127.0.0.1:3000`.

On QNX, `common/transport.c` uses real QNX message passing (`name_attach`, `MsgSend`,
`MsgReceive`, `MsgReply`) instead of the Unix socket, and the build links `-lsocket`.
That half has **not been compiled yet** (no QNX on the Mac). Send any errors back.

## Known limits

- The guidance call happens in the gateway's loop, after the reply. While it runs (about 0.1 s
  normally, at most `--timeout-ms`), the next reading waits. The current alarm never does.
  A later improvement is a separate thread for guidance.
- `cds/cards.c` reads exactly the CDS Hooks card shape, not general JSON.
- The HTTP client needs a numeric IP (`127.0.0.1`), not a name like `localhost`.
