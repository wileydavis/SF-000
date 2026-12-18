# Authoring platform checks

| Check | How to run | What it covers |
| --- | --- | --- |
| `--test` (exchangeTest, authoringTest) | In the full suite. `SF000_TEST_NEW=4 SF-000 --test` for these alone. | Exchange export, plan and import with every refusal; preservation of unknown fields; the catalog; every draft operation through `Session::authoringDo`. |
| `--bridgetest` | `SF-000 --bridgetest` | The whole workflow over HTTP against a real second-rig process: access checks, pairing, draft, audition, edits heard, Learn, cancel, gestures, batches, stacks, save and retry, rig crash and restore, recover, library import, reopen from disk. |
| `--authoring fixtures DIR` | Regenerates `authoring/fixtures/` and checks every fixture against two libraries. | Fixtures and `expected.json`. |
| `page_test.py` | `SF-000 --bridgeserve 600 --library /tmp/serve &` then `python3 page_test.py` (needs Playwright and Chrome). | The reference page in a real browser under its Content-Security-Policy: pair, open, play, edit, Learn, capture, stack stop, save, reload, export, a library export as `.sf000` and its re-import, close. No external requests. |
| `measure.py` | Same server, then `python3 measure.py`. | Timings reported in `docs/authoring/RESULTS.md`. |

Both scripts read `/tmp/serve/authoring/bridge.json`.
