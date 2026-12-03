// safeapi/optimizer.cpp – Security-preserving IR optimizer.
// C++20 | SafeAPI compiler – Milestone 6

#include "optimizer.hpp"

#include <algorithm>
#include <format>
#include <sstream>
#include <unordered_set>

namespace safeapi {

// ===========================================================================
// OptKind name
// ===========================================================================

std::string_view opt_kind_name(OptKind k) {
    switch (k) {
    case OptKind::ConstantFolded:       return "ConstantFolded";
    case OptKind::BoolSimplified:       return "BoolSimplified";
    case OptKind::DuplicateRemoved:     return "DuplicateRemoved";
    case OptKind::DeadRuleRemoved:      return "DeadRuleRemoved";
    case OptKind::CommonCondExtracted:  return "CommonCondExtracted";
    case OptKind::RuleReordered:        return "RuleReordered";
    case OptKind::NoChange:             return "NoChange";
    }
    return "Unknown";
}

// ===========================================================================
// OptResult serialization
// ===========================================================================

std::string OptResult::to_json() const {
    std::ostringstream o;
    o << "{\n  \"ok\": " << (ok ? "true" : "false") << ",\n";
    if (!rejected_reason.empty())
        o << "  \"rejected_reason\": \"" << rejected_reason << "\",\n";
    o << "  \"changes\": " << changes() << ",\n";
    o << "  \"records\": [\n";
    bool first = true;
    for (const auto& r : records) {
        if (r.kind == OptKind::NoChange) continue;
        if (!first) o << ",\n";
        o << "    {\"kind\": \"" << opt_kind_name(r.kind) << "\","
          << " \"rule_id\": " << r.rule_id << ","
          << " \"description\": \"" << r.description << "\"}";
        first = false;
    }
    o << "\n  ]\n}";
    return o.str();
}

// ===========================================================================
// Helper: is a condition a literal true/false?
// ===========================================================================

static bool is_literal_true(const IRCondition& c) {
    return c.kind == IRCondition::Kind::Literal && c.value.raw == "true";
}
static bool is_literal_false(const IRCondition& c) {
    return c.kind == IRCondition::Kind::Literal && c.value.raw == "false";
}

// ===========================================================================
// Constant fold pass: fold literals in conditions
// ===========================================================================

namespace {

class ConstantFoldPass : public IPass {
public:
    std::string_view name() const override { return "constant-fold"; }

    PassResult run(IRModule& mod, DiagnosticEngine& /*diag*/) override {
        PassResult res;
        res.pass_name = std::string(name());
        changes_ = 0;

        for (auto& rule : mod.rules) {
            if (!rule.condition.has_value() || !*rule.condition) continue;
            auto folded = fold(*rule.condition);
            if (folded != *rule.condition) {
                rule.condition = folded;
                ++changes_;
            }
        }

        if (changes_ == 0) res.ok = true;
        return res;
    }

private:
    int changes_ = 0;

    std::shared_ptr<IRCondition> fold(std::shared_ptr<IRCondition> cond) {
        if (!cond) return cond;

        // Recurse into children first
        for (auto& child : cond->children)
            child = fold(child);

        switch (cond->kind) {
        case IRCondition::Kind::UnaryNot:
            if (!cond->children.empty()) {
                auto& c = cond->children[0];
                if (is_literal_true(*c)) {
                    auto f = std::make_shared<IRCondition>();
                    f->kind = IRCondition::Kind::Literal;
                    f->value.raw = "false"; ++changes_; return f;
                }
                if (is_literal_false(*c)) {
                    auto t = std::make_shared<IRCondition>();
                    t->kind = IRCondition::Kind::Literal;
                    t->value.raw = "true"; ++changes_; return t;
                }
            }
            break;

        case IRCondition::Kind::BinaryAnd:
            if (cond->children.size() >= 2) {
                auto& l = cond->children[0];
                auto& r = cond->children[1];
                if (is_literal_false(*l) || is_literal_false(*r)) {
                    auto f = std::make_shared<IRCondition>();
                    f->kind = IRCondition::Kind::Literal;
                    f->value.raw = "false"; ++changes_; return f;
                }
                if (is_literal_true(*l)) { ++changes_; return r; }
                if (is_literal_true(*r)) { ++changes_; return l; }
            }
            break;

        case IRCondition::Kind::BinaryOr:
            if (cond->children.size() >= 2) {
                auto& l = cond->children[0];
                auto& r = cond->children[1];
                if (is_literal_true(*l) || is_literal_true(*r)) {
                    auto t = std::make_shared<IRCondition>();
                    t->kind = IRCondition::Kind::Literal;
                    t->value.raw = "true"; ++changes_; return t;
                }
                if (is_literal_false(*l)) { ++changes_; return r; }
                if (is_literal_false(*r)) { ++changes_; return l; }
            }
            break;

        case IRCondition::Kind::Comparison:
            // Fold "x == x" where x is literal
            if (cond->children.size() >= 2 &&
                cond->children[0]->kind == IRCondition::Kind::Literal &&
                cond->children[1]->kind == IRCondition::Kind::Literal) {
                bool eq = cond->children[0]->value.raw == cond->children[1]->value.raw;
                if (cond->op == "==" || cond->op == "EQ") {
                    auto t = std::make_shared<IRCondition>();
                    t->kind = IRCondition::Kind::Literal;
                    t->value.raw = eq ? "true" : "false";
                    ++changes_; return t;
                }
                if (cond->op == "!=" || cond->op == "NEQ") {
                    auto t = std::make_shared<IRCondition>();
                    t->kind = IRCondition::Kind::Literal;
                    t->value.raw = !eq ? "true" : "false";
                    ++changes_; return t;
                }
            }
            break;

        default: break;
        }
        return cond;
    }
};

// ===========================================================================
// Bool simplify pass: remove tautologies, eliminate unreachable arms
// ===========================================================================

class BoolSimplifyPass : public IPass {
public:
    std::string_view name() const override { return "bool-simplify"; }

    PassResult run(IRModule& mod, DiagnosticEngine&) override {
        PassResult res;
        res.pass_name = std::string(name());
        // Defer to ConstantFold – Bool simplify is already covered for AND/OR/NOT
        // This pass additionally removes rules whose condition folds to 'false'
        // (unreachable rules) — but ONLY ALLOW rules; never remove DENY rules.
        std::size_t removed = 0;
        auto it = mod.rules.begin();
        while (it != mod.rules.end()) {
            if (it->action == RuleAction::ALLOW &&
                it->condition.has_value() && *it->condition &&
                is_literal_false(**it->condition)) {
                it = mod.rules.erase(it);
                ++removed;
            } else {
                ++it;
            }
        }
        if (removed == 0) res.ok = true;
        return res;
    }
};

// ===========================================================================
// Dedup pass: remove exact-duplicate rules
// ===========================================================================

static std::string rule_key(const IRRule& r) {
    return std::format("{}|{}|{}|{}|{}|{}",
        static_cast<int>(r.action),
        static_cast<int>(r.method),
        r.route, r.role,
        r.require_auth ? "1" : "0",
        r.condition.has_value() && *r.condition ? (*r.condition)->to_json() : "");
}

class DedupPass : public IPass {
public:
    std::string_view name() const override { return "dedup"; }

    PassResult run(IRModule& mod, DiagnosticEngine&) override {
        PassResult res;
        res.pass_name = std::string(name());

        std::unordered_set<std::string> seen;
        std::size_t removed = 0;
        auto it = mod.rules.begin();
        while (it != mod.rules.end()) {
            auto key = rule_key(*it);
            if (seen.count(key)) {
                it = mod.rules.erase(it);
                ++removed;
            } else {
                seen.insert(key);
                ++it;
            }
        }
        if (removed == 0) res.ok = true;
        return res;
    }
};

// ===========================================================================
// Dead rule pass: remove ALLOW rules shadowed by an earlier DENY
// ===========================================================================

class DeadRulePass : public IPass {
public:
    std::string_view name() const override { return "dead-rule"; }

    PassResult run(IRModule& mod, DiagnosticEngine&) override {
        PassResult res;
        res.pass_name = std::string(name());
        // Collect unconditional DENY rules (no condition or condition == true)
        struct DenyKey { std::string route; std::string role; HttpMethod method; };
        std::vector<DenyKey> unconditional_denies;
        for (const auto& r : mod.rules) {
            if (r.action != RuleAction::DENY) continue;
            bool unconditional = !r.condition.has_value() ||
                                  !(*r.condition) ||
                                  is_literal_true(**r.condition);
            if (unconditional)
                unconditional_denies.push_back({r.route, r.role, r.method});
        }

        // Remove ALLOW rules that are fully covered by an unconditional deny
        std::size_t removed = 0;
        auto it = mod.rules.begin();
        while (it != mod.rules.end()) {
            if (it->action != RuleAction::ALLOW) { ++it; continue; }
            bool shadowed = false;
            for (const auto& dk : unconditional_denies) {
                bool route_match = dk.route == it->route || dk.route == "*" || it->route == dk.route;
                bool method_match = dk.method == HttpMethod::ALL || dk.method == it->method;
                bool role_match   = dk.role == it->role;
                if (route_match && method_match && role_match) { shadowed = true; break; }
            }
            if (shadowed) {
                it = mod.rules.erase(it);
                ++removed;
            } else {
                ++it;
            }
        }
        if (removed == 0) res.ok = true;
        return res;
    }
};

// ===========================================================================
// Deny-first pass: reorder so DENY rules always precede ALLOW rules
// ===========================================================================

class DenyFirstPass : public IPass {
public:
    std::string_view name() const override { return "deny-first"; }

    PassResult run(IRModule& mod, DiagnosticEngine&) override {
        PassResult res;
        res.pass_name = std::string(name());
        // Stable sort: DENY before ALLOW, preserve relative order within each group
        std::stable_sort(mod.rules.begin(), mod.rules.end(),
            [](const IRRule& a, const IRRule& b) {
                return (a.action == RuleAction::DENY) > (b.action == RuleAction::DENY);
            });
        res.ok = true;
        return res;
    }
};

} // anonymous namespace

// ===========================================================================
// Pass factories
// ===========================================================================

std::unique_ptr<IPass> make_constant_fold_pass() { return std::make_unique<ConstantFoldPass>(); }
std::unique_ptr<IPass> make_bool_simplify_pass() { return std::make_unique<BoolSimplifyPass>(); }
std::unique_ptr<IPass> make_dedup_pass()         { return std::make_unique<DedupPass>(); }
std::unique_ptr<IPass> make_dead_rule_pass()     { return std::make_unique<DeadRulePass>(); }
std::unique_ptr<IPass> make_deny_first_pass()    { return std::make_unique<DenyFirstPass>(); }

// ===========================================================================
// IROptimizer::optimize
// ===========================================================================

bool IROptimizer::run_safe(IPass& pass, IRModule& mod, DiagnosticEngine& diag,
                            OptResult& result) const {
    // Verify before
    IRVerifier verifier;
    auto pre = verifier.verify(mod);
    if (!pre.ok) {
        result.ok = false;
        result.rejected_reason = std::format(
            "Pre-verification failed before pass '{}': {}",
            pass.name(), pre.errors.empty() ? "unknown" : pre.errors[0]);
        return false;
    }

    // Snapshot before (for differential testing)
    std::string before_snap = mod.to_json();

    // Run the pass
    auto pres = pass.run(mod, diag);

    // Verify after
    auto post = verifier.verify(mod);
    if (!post.ok) {
        // Transformation broke the IR — REJECT and note it
        result.ok = false;
        result.rejected_reason = std::format(
            "Post-verification failed after pass '{}': {}",
            pass.name(), post.errors.empty() ? "unknown" : post.errors[0]);
        return false;
    }

    OptRecord rec;
    rec.kind        = OptKind::NoChange;
    rec.rule_id     = 0;
    rec.description = std::format("Pass '{}' completed", pass.name());
    rec.before_json = before_snap;
    rec.after_json  = mod.to_json();

    if (cfg_.verbose && before_snap != rec.after_json)
        rec.kind = OptKind::NoChange; // will be overridden by specific passes

    result.records.push_back(std::move(rec));
    return true;
}

OptResult IROptimizer::optimize(IRModule& mod, DiagnosticEngine& diag) const {
    OptResult result;

    // Build pass pipeline
    std::vector<std::unique_ptr<IPass>> passes;
    if (cfg_.deny_first)     passes.push_back(make_deny_first_pass());
    if (cfg_.constant_fold)  passes.push_back(make_constant_fold_pass());
    if (cfg_.bool_simplify)  passes.push_back(make_bool_simplify_pass());
    if (cfg_.dedup)          passes.push_back(make_dedup_pass());
    if (cfg_.dead_rule)      passes.push_back(make_dead_rule_pass());

    for (auto& pass : passes) {
        if (!run_safe(*pass, mod, diag, result)) {
            // Reject — stop pipeline
            return result;
        }
    }

    result.ok = true;
    return result;
}

} // namespace safeapi
