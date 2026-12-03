# Compiler design

The supported compiler is C++20. `SourceFile` owns source text and location information. `Lexer` emits tokens and diagnostics; the recursive-descent `Parser` creates AST declarations and expressions, with recovery and expression depth guards. `SemanticAnalyzer` collects declarations, validates references, types and role inheritance, and emits errors/warnings. `IRLowering` produces typed policy structures with source provenance. `IRVerifier` validates structural references and condition shapes.

`PolicyGraph` builds the Security Policy Interaction Graph from typed IR. `SecurityAnalyzer` combines graph relationships and policy rules into findings. `ReferenceInterpreter` evaluates concrete request contexts. `BoundedVerifier` explores a sampled request domain. `IROptimizer` runs configurable passes and verifies transformed IR. `JSCodeGenerator` emits executable CommonJS middleware plus metadata. The CLI orchestrates these phases; tools in `compiler/tools/` link the same library for measurements and differential testing.

Supported CLI switches are `--lex-only`, `--parse-only`, `--semantic-only`, `--ir-only`, `--no-security`, `--no-optimize`, `--verify`, `-v`, `--help`, `--version`, `-o FILE`, and `--output-dir DIR`. Formats for `-f` are `json`, `js`, `ir`, `graph`, `security`, and `verify`. Parse-only reports an AST node count, not a serialized AST. Use `npm run build:compiler`, then on Windows:

```powershell
$env:Path = 'C:/Program Files/CodeBlocks/MinGW/bin;' + $env:Path
./build/compiler/safeapi.exe examples/runtime-demo.safe --lex-only
./build/compiler/safeapi.exe examples/runtime-demo.safe --parse-only
./build/compiler/safeapi.exe examples/runtime-demo.safe -f js --output-dir build/demo-policy
```

On other toolchains use the compiler's own runtime library search path; the POSIX executable has no `.exe` suffix.

The seven bundle files are `policy.generated.js`, `policy.manifest.json`, `policy.diagnostics.json`, `policy.analysis.json`, `policy.graph.json`, `policy.ir.json` and `policy.source-map.json`. The runtime separately invokes `--ir-only --no-optimize -f ir` and `-f verify` to add `policy.original-ir.json` and `policy.verification.json`. The manifest pins compiler version `1.0.0`, language version `1.0` and the legacy target label `javascript-esm`, although output is CommonJS. Its expanded FNV-1a hashes are integrity metadata, not cryptographic SHA-256. The runtime adds SHA-256 pins in SQLite for all nine files.

Generated exports include `safeapi_authorize`, `safeapi_authorizeFields`, and `createSafeAPIMiddleware`. The adapter supplies trusted identity/resource callbacks and receives decision provenance. The VM loader disallows dynamic string/Wasm code generation and limits initialization, but is not a sandbox for hostile compiled code. See [algorithms and bounds](ALGORITHMS.md).
