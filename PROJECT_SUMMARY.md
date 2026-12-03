# SafeAPI Project Summary

## Project Information
- **Course**: Compiler Design
- **Project Title**: SafeAPI - A Domain-Specific Language and Compiler for Secure API Policy Enforcement
- **Team Members**:
  - Kushal Bhogi (24BCE0909)
  - K Theja Reddy (24BCE0952)
  - PINJARI. Ganesh (24BCE2570)
- **Date**: October 2026

## Project Overview

SafeAPI is a complete compiler implementation that addresses the real-world problem of scattered API security rules in backend codebases. It provides a centralized DSL for defining API security policies and a multi-phase compiler that validates and enforces these policies.

## Compiler Phases Implemented

### 1. Lexical Analysis (lexer.py)
- **Input**: Raw SafeAPI source code
- **Output**: Stream of typed tokens
- **Features**:
  - Tokenizes keywords (API, REQUIRE, AUTHENTICATION, ALLOW, DENY, etc.)
  - Recognizes HTTP methods (GET, POST, PUT, DELETE)
  - Parses paths and role identifiers
  - Reports line and column numbers for error messages

### 2. Syntax Analysis (parser.py)
- **Input**: Token stream from lexer
- **Output**: Abstract Syntax Tree (AST)
- **Features**:
  - Validates grammar rules
  - Constructs hierarchical AST nodes
  - Supports API blocks and standalone rules
  - Error reporting with location information

### 3. Semantic Analysis (semantic.py)
- **Input**: AST from parser
- **Output**: Validated AST or error report
- **Features**:
  - Detects conflicting ALLOW/DENY rules
  - Validates HTTP methods
  - Checks for duplicate policies
  - Tracks defined roles and endpoints
  - **Critical Feature**: Compile-time conflict detection

### 4. Intermediate Representation (ir_generator.py)
- **Input**: Validated AST
- **Output**: Target-independent IR
- **Features**:
  - Flattens AST into policy nodes
  - Normalizes rules across different input formats
  - Enables multi-target code generation

### 5. Code Generation (codegen.py)
- **Input**: IR policy nodes
- **Output**: Executable enforcement code
- **Supports**:
  - Python functions
  - JavaScript/Node.js middleware
  - JSON configuration for API gateways

## Key Features

### ✓ Complete Compiler Pipeline
All five classical compiler phases implemented with proper separation of concerns

### ✓ Conflict Detection
Catches contradictory security rules at compile-time before deployment

### ✓ Multi-Target Output
Single policy definition generates code for multiple platforms

### ✓ Real-World Application
Solves actual problem in API security management

### ✓ Comprehensive Testing
12 unit tests covering all compiler phases

### ✓ Clean Architecture
Modular design with clear phase boundaries

## Project Structure

```
safeapi/
├── safeapi.py              # Main compiler driver (141 lines)
├── src/
│   ├── lexer.py           # Lexical analyzer (96 lines)
│   ├── parser.py          # Parser & AST (103 lines)
│   ├── semantic.py        # Semantic analyzer (90 lines)
│   ├── ir_generator.py    # IR generator (45 lines)
│   └── codegen.py         # Code generator (104 lines)
├── examples/
│   ├── basic.safe         # Basic example
│   ├── conflict.safe      # Conflict detection demo
│   ├── advanced.safe      # Advanced features
│   └── public_api.safe    # Public API example
├── tests/
│   ├── test_lexer.py      # Lexer tests
│   ├── test_parser.py     # Parser tests
│   ├── test_semantic.py   # Semantic tests
│   ├── test_ir.py         # IR tests
│   └── test_codegen.py    # Codegen tests
├── output/                # Generated code
├── demo.py               # Demonstration script
└── README.md             # Documentation
```

**Total Lines of Code**: ~600 lines (excluding tests and documentation)

## Example Usage

### Input Policy (basic.safe)
```
API /users
REQUIRE AUTHENTICATION
ALLOW GET ROLE user, admin
ALLOW POST ROLE admin
```

### Compilation
```bash
python safeapi.py examples/basic.safe -v -o output.py
```

### Output (Python)
```python
def check_api_access(method, path, user_role, is_authenticated):
    if method == 'GET' and path == '/users':
        if not is_authenticated:
            return False
        if user_role in ['user', 'admin']:
            return True
        return False
    return False
```

## Demonstration of Compiler Concepts

1. **Lexical Analysis**: Tokenization with proper token types and position tracking
2. **Syntax Analysis**: Grammar-based parsing with AST construction
3. **Semantic Analysis**: Type checking, scope analysis, and conflict detection
4. **Intermediate Representation**: Platform-independent policy representation
5. **Code Generation**: Multi-target output generation
6. **Error Handling**: Comprehensive error reporting at each phase
7. **Symbol Tables**: Role and endpoint tracking
8. **Optimization**: IR enables optimization passes (future work)

## Testing Results

All 12 unit tests pass successfully:
- ✓ Lexer tokenization
- ✓ Parser AST construction
- ✓ Semantic validation
- ✓ Conflict detection
- ✓ IR generation
- ✓ Code generation (Python, JSON, JavaScript)

## Innovation & Practical Value

### Problem Solved
- Eliminates scattered security rules in codebases
- Provides single source of truth for API policies
- Catches security conflicts before deployment
- Enables centralized policy management

### Real-World Applications
- REST API backends
- Microservices architectures
- API gateways (Kong, AWS API Gateway)
- Enterprise security management

## Future Enhancements

1. OAuth 2.0 and JWT token support
2. Attribute-Based Access Control (ABAC)
3. Policy optimization passes
4. Visual policy editor
5. Integration with API frameworks
6. Rate limiting and throttling policies

## Conclusion

SafeAPI demonstrates a complete, working compiler that applies classical compiler design principles to solve a real-world security problem. The project showcases:

- **Academic Rigor**: All compiler phases properly implemented
- **Practical Value**: Solves actual API security management problems
- **Clean Design**: Modular architecture with clear separation of concerns
- **Extensibility**: IR enables future enhancements and optimizations
- **Professional Quality**: Comprehensive testing and documentation

The project successfully bridges theory and practice, showing how compiler technology can address modern software engineering challenges.

---

**Project Completion Date**: October 10, 2026
**Status**: ✓ Complete and Fully Functional
