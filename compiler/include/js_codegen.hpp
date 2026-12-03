#pragma once
// safeapi/js_codegen.hpp – JavaScript code generator (from typed IR).
// C++20 | SafeAPI compiler – Milestone 6
//
// Produces a bundle of files under an output directory:
//   policy.generated.js     – executable Express middleware
//   policy.ir.json          – final optimized IR
//   policy.graph.json       – SPIG graph
//   policy.analysis.json    – security analysis findings
//   policy.diagnostics.json – compiler diagnostics
//   policy.manifest.json    – build metadata and artifact hashes
//   policy.source-map.json  – line-level source map

#include "typed_ir.hpp"
#include "policy_graph.hpp"
#include "security_analyzer.hpp"
#include "diagnostic.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace safeapi {

// ===========================================================================
// Source-map entry
// ===========================================================================

struct SourceMapEntry {
    int         generated_line;     ///< 1-based line in policy.generated.js
    std::string rule_provenance;    ///< "rule#N" or "field_rule#N"
    SourceSpan  original_span;      ///< location in .safe source
    std::string description;
};

// ===========================================================================
// Build configuration (recorded in manifest)
// ===========================================================================

struct BuildConfig {
    std::string compiler_version = "1.0.0";
    std::string target           = "javascript-esm";
    bool        optimized        = true;
    bool        debug_info       = true;
    std::string timestamp;          ///< ISO-8601 UTC timestamp
};

// ===========================================================================
// Generated artifact set
// ===========================================================================

struct GeneratedArtifacts {
    std::string js_middleware;          ///< content of policy.generated.js
    std::string ir_json;                ///< content of policy.ir.json
    std::string graph_json;             ///< content of policy.graph.json
    std::string analysis_json;          ///< content of policy.analysis.json
    std::string diagnostics_json;       ///< content of policy.diagnostics.json
    std::string manifest_json;          ///< content of policy.manifest.json
    std::string source_map_json;        ///< content of policy.source-map.json

    std::vector<SourceMapEntry> source_map;
    bool ok = false;                    ///< true only when ALL artifacts are valid
};

// ===========================================================================
// Code-generation options
// ===========================================================================

struct JSCodegenOptions {
    bool emit_source_map   = true;
    bool emit_audit_log    = true;      ///< generate audit log calls
    bool strict_mode       = true;      ///< add "use strict"; at top
    bool include_invariant_checks = true;
    bool debug_comments    = true;      ///< inline comments from rule provenance
};

// ===========================================================================
// JavaScript Code Generator
// ===========================================================================

class JSCodeGenerator {
public:
    explicit JSCodeGenerator(JSCodegenOptions opts = {}) : opts_(opts) {}

    /// Generate all artifacts from a validated, optimized IR module.
    GeneratedArtifacts generate(
        const IRModule&              mod,
        const PolicyGraph&           graph,
        const std::vector<Finding>&  findings,
        const DiagnosticEngine&      diag,
        const BuildConfig&           build_cfg,
        const std::string&           source_path) const;

    /// Write generated artifacts to output_dir atomically.
    /// Returns true on success. On failure, no files in output_dir are modified.
    bool write_artifacts(const GeneratedArtifacts& arts,
                         const std::filesystem::path& output_dir) const;

private:
    JSCodegenOptions opts_;

    // -- JS generation helpers --
    std::string emit_header(const IRModule& mod, const BuildConfig& cfg) const;
    std::string emit_role_hierarchy(const IRModule& mod,
                                    std::vector<SourceMapEntry>& sm, int& line) const;
    std::string emit_sensitive_fields(const IRModule& mod) const;
    std::string emit_route_matcher(const IRModule& mod) const;
    std::string emit_condition_evaluator() const;
    std::string emit_rule_table(const IRModule& mod,
                                 std::vector<SourceMapEntry>& sm, int& line) const;
    std::string emit_field_rule_table(const IRModule& mod,
                                       std::vector<SourceMapEntry>& sm, int& line) const;
    std::string emit_auth_function(const IRModule& mod) const;
    std::string emit_field_auth_function(const IRModule& mod) const;
    std::string emit_invariant_checker(const IRModule& mod) const;
    std::string emit_middleware(const IRModule& mod) const;
    std::string emit_exports() const;
    std::string emit_validator() const;

    // -- Manifest / source-map helpers --
    std::string build_manifest(const GeneratedArtifacts& arts,
                                const BuildConfig& cfg,
                                const std::string& source_path) const;
    std::string build_source_map(const std::vector<SourceMapEntry>& sm) const;
    std::string sha256_hex(const std::string& data) const;

    // -- Escaping --
    static std::string js_string(const std::string& s);
    static std::string js_regex(const std::string& route_pattern);
    static std::string condition_to_js(const IRCondition& cond, int depth = 0);
};

} // namespace safeapi
