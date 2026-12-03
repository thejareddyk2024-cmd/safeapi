#pragma once
#include "parser.hpp"
#include <ostream>

namespace safeapi {
inline std::string inspection_quote(std::string_view text) {
    std::string out = "\"";
    const char* hex = "0123456789abcdef";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c < 32) { out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15]; }
        else out += c;
    }
    return out + '"';
}
struct InspectionVisitor : ASTVisitor {
    std::ostream& out;
    bool first = true;
    explicit InspectionVisitor(std::ostream& stream) : out(stream) {}
    void node(const ASTNode& n, const char* kind) {
        if (!first) out << ',';
        first = false;
        out << "{\"kind\":" << inspection_quote(kind)
            << ",\"line\":" << n.span.start.line << ",\"column\":" << n.span.start.column
            << ",\"start\":" << n.span.start.offset << ",\"end\":" << n.span.end.offset
            << ",\"endLine\":" << n.span.end.line << '}';
    }
    void visit(const PolicyDecl& n) override { node(n, "Policy declaration"); }
    void visit(const ImportDecl& n) override { node(n, "Import declaration"); }
    void visit(const VersionDecl& n) override { node(n, "Version declaration"); }
    void visit(const RoleDecl& n) override { node(n, "Role declaration"); }
    void visit(const ResourceDecl& n) override { node(n, "Resource declaration"); }
    void visit(const EndpointDecl& n) override { node(n, "API declaration"); }
    void visit(const RuleStmt& n) override { node(n, "Access rule"); }
    void visit(const FieldPermissionStmt& n) override { node(n, "Field permission"); }
    void visit(const OwnershipRule& n) override { node(n, "Ownership rule"); }
    void visit(const InvariantDecl& n) override { node(n, "Invariant declaration"); }
    void visit(const TestDecl& n) override { node(n, "Test declaration"); }
};
inline void inspect_frontend(const std::vector<Token>& tokens, const Program& program,
                             const Parser& parser, const DiagnosticEngine& diagnostics) {
    std::cout << "{\"parser\":\"Recursive descent\",\"tokens\":[";
    bool first = true;
    for (const auto& t : tokens) {
        if (!first) std::cout << ',';
        first = false;
        std::cout << "{\"kind\":" << inspection_quote(t.kind_name()) << ",\"value\":" << inspection_quote(t.value)
            << ",\"line\":" << t.span.start.line << ",\"column\":" << t.span.start.column << '}';
    }
    std::cout << "],\"statements\":[";
    InspectionVisitor visitor(std::cout);
    program.accept_all(visitor);
    std::cout << "],\"steps\":[";
    first = true;
    for (const auto& s : parser.trace()) {
        if (!first) std::cout << ',';
        first = false;
        std::cout << "{\"action\":" << inspection_quote(s.action) << ",\"rule\":" << inspection_quote(s.rule)
            << ",\"token\":" << inspection_quote(s.token) << ",\"value\":" << inspection_quote(s.value)
            << ",\"position\":" << s.position << ",\"line\":" << s.line << ",\"column\":" << s.column
            << ",\"depth\":" << s.depth << '}';
    }
    std::cout << "],\"truncated\":" << (parser.trace_truncated() ? "true" : "false")
        << ",\"errors\":" << diagnostics.error_count() << ",\"diagnostics\":" << inspection_quote(diagnostics.render()) << '}';
}
}
