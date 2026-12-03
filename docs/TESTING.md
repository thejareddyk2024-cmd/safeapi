# Testing and release acceptance

Use Node 24+, npm, CMake 3.20+, a C++20 compiler with `std::format`, Git/network for Catch2, and Playwright Chromium. From the root:

```sh
npm ci
npm run build:all
npx playwright install chromium
npm run verify:milestone8
npm run benchmark
```

For a fresh source-copy installation/build rather than a cached build:

```sh
npm run verify:milestone8:clean
```

The clean runner copies only source/configuration directories to a unique folder beneath `build`, excluding dependencies, caches, databases and generated outputs, then runs installation and all checks there. Logs stay in that copy and the outer `build/m8-clean-result.json` records its path/exit. Since the supplied folder lacks `.git`, this demonstrates source-copy reproducibility, not a verified clean Git checkout.

`verify:milestone8` executes the Milestone 7 installation/build/HTTP/browser gate, copies its detailed logs, then runs QA, docs/example consistency and the executable demo. It writes every step's command, exit and PASS/FAIL/NOT RUN result to `build/m8-acceptance/results.json`. It exits nonzero on any failed correctness step. Benchmarks are intentionally separate. The final report distinguishes sanitizer/toolchain limitations from passing tests.

Individual commands: `test:compiler` runs CTest; `test:milestone6` executes generated middleware and counterexamples; `test:qa` runs 512 seeded reference/optimized/generated decisions, 80 malformed parser inputs and metadata escaping; `test:backend` builds TypeScript and runs real SQLite/compiler/HTTP integration and reliability tests; `build:frontend` builds production assets; `test:frontend` runs Chromium interactions on the real service. `check:docs` compiles example bundles and checks JSON/local documentation links. `demo` verifies the documented HTTP sequence. Python tests target the older compiler and are not part of this C++ runtime gate.

Backend tests cover credential/expiry/spoofing, ownership, field reads/writes, deny precedence, rate limits, candidate lifecycle, rollback, tampering, persistence and failures. Reliability regressions additionally cover a closed DB's post-response audit path and compiler-lock recovery after directory failure. Browser tests cover source editing, actual compilation, graph selection, original IR, verification/counterexamples, request traces, activation/rollback and error/loading states. Network fault injection is explicitly limited to UI presentation tests.

The Windows GCC 14.2 toolchain was probed with `g++ -fsanitize=address,undefined`: linking fails because `libasan` and `libubsan` are absent. Sanitizer execution is BLOCKED/unsupported on this toolchain, not PASS. On a supported GCC/Clang environment configure a separate CMake build with `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"` and `-DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"`, build it and run its CTest suite. Such a run is not claimed here.

Assertions are never replaced with success placeholders. Missing browser binaries require `npx playwright install chromium`; occupied browser-test ports 31990/5199 must be freed by their owner. Temporary test databases are isolated from demo data. Full evidence and failures are in [the release report](../MILESTONE_8_REPORT.md).
