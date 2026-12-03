// safeapi/ast.cpp – AST utilities.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "ast.hpp"
#include <stdexcept>

namespace safeapi {

std::string_view http_method_name(HttpMethod m) {
    switch (m) {
        case HttpMethod::GET:     return "GET";
        case HttpMethod::POST:    return "POST";
        case HttpMethod::PUT:     return "PUT";
        case HttpMethod::PATCH:   return "PATCH";
        case HttpMethod::DELETE:  return "DELETE";
        case HttpMethod::HEAD:    return "HEAD";
        case HttpMethod::OPTIONS: return "OPTIONS";
        case HttpMethod::ALL:     return "*";
    }
    return "?";
}

HttpMethod token_to_http_method(TokenKind k) {
    switch (k) {
        case TokenKind::GET:     return HttpMethod::GET;
        case TokenKind::POST:    return HttpMethod::POST;
        case TokenKind::PUT:     return HttpMethod::PUT;
        case TokenKind::PATCH:   return HttpMethod::PATCH;
        case TokenKind::DELETE:  return HttpMethod::DELETE;
        case TokenKind::HEAD:    return HttpMethod::HEAD;
        case TokenKind::OPTIONS: return HttpMethod::OPTIONS;
        case TokenKind::STAR:    return HttpMethod::ALL;
        default:
            throw std::logic_error("token_to_http_method: not an HTTP method token");
    }
}

} // namespace safeapi
