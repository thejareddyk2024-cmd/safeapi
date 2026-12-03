#pragma once
#include "ir.hpp"
#include <string>
#include <vector>

namespace safeapi {

class CodeGenerator {
public:
    std::string generate_javascript(const std::vector<PolicyNode>& policies);
    std::string generate_json(const std::vector<PolicyNode>& policies);
    std::string generate_typescript_types();

private:
    void emit_js_function_header(std::ostringstream& out);
    void emit_js_policy_check(std::ostringstream& out, const PolicyNode& policy);
    void emit_js_function_footer(std::ostringstream& out);
};

} // namespace safeapi
