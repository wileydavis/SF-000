# SF-000 Grid

Read START-HERE.md and DECISIONS.md. Work from grid on a codex/ or claude/ topic branch. Check concurrent edits and do not overwrite another checkout. Keep main stable until Wiley has tested a release. Include base revision, tests, hardware checks and rollback steps in the handoff.

Normal R4 launches share the SF-000 session. Never exercise migration tests on personal data. Do not commit sessions, model files or media. Keep the audio callback free of locks, allocation and disk access. Preserve lane ordering, normal bypass and compatibility with Build 178. Run --gridcheck and tests/rabbit-dsp.cpp. Measure real-time behavior with Grid controllers and audio hardware separately.
