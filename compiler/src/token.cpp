// safeapi/token.cpp – Token utilities.
// C++20 | SafeAPI compiler front-end – Milestone 3

#include "token.hpp"

#include <unordered_map>

namespace safeapi {

// ---------------------------------------------------------------------------
// Keyword table  (matches LANGUAGE_SPEC §2.2)
// ---------------------------------------------------------------------------
static const std::unordered_map<std::string_view, TokenKind> kKeywords = {
    // Core keywords
    {"ALLOW",          TokenKind::ALLOW},
    {"AND",            TokenKind::AND},
    {"API",            TokenKind::API},
    {"AS",             TokenKind::AS},
    {"AUTHENTICATION", TokenKind::AUTHENTICATION},
    {"BOOLEAN",        TokenKind::BOOLEAN},
    {"boolean",        TokenKind::BOOLEAN},
    {"CAN",            TokenKind::CAN},
    {"DATE",           TokenKind::DATE},
    {"date",           TokenKind::DATE},
    {"DAY",            TokenKind::DAY},
    {"DELETE",         TokenKind::DELETE},
    {"DENY",           TokenKind::DENY},
    {"DESCRIPTION",    TokenKind::DESCRIPTION},
    {"EXPECT",         TokenKind::EXPECT},
    {"EXTENDS",        TokenKind::EXTENDS},
    {"FALSE",          TokenKind::FALSE_KW},
    {"false",          TokenKind::FALSE_KW},
    {"FIELD",          TokenKind::FIELD},
    {"FOR",            TokenKind::FOR},
    {"GET",            TokenKind::GET},
    {"HEAD",           TokenKind::HEAD},
    {"HOUR",           TokenKind::HOUR},
    {"IF",             TokenKind::IF},
    {"IMPORT",         TokenKind::IMPORT},
    {"INVARIANT",      TokenKind::INVARIANT},
    {"MINUTE",         TokenKind::MINUTE},
    {"NOT",            TokenKind::NOT},
    {"NULL",           TokenKind::NULL_KW},
    {"null",           TokenKind::NULL_KW},
    {"NUMBER",         TokenKind::NUMBER},
    {"number",         TokenKind::NUMBER},
    {"OBJECT",         TokenKind::OBJECT},
    {"object",         TokenKind::OBJECT},
    {"ON",             TokenKind::ON},
    {"OPTIONS",        TokenKind::OPTIONS},
    {"OR",             TokenKind::OR},
    {"OWNER",          TokenKind::OWNER},
    {"PATCH",          TokenKind::PATCH},
    {"PER",            TokenKind::PER},
    {"PERMISSIONS",    TokenKind::PERMISSIONS},
    {"POLICY",         TokenKind::POLICY},
    {"POST",           TokenKind::POST},
    {"PUT",            TokenKind::PUT},
    {"RATE_LIMIT",     TokenKind::RATE_LIMIT},
    {"REQUEST",        TokenKind::REQUEST},
    {"REQUIRE",        TokenKind::REQUIRE},
    {"RESOURCE",       TokenKind::RESOURCE},
    {"ROLE",           TokenKind::ROLE},
    {"SECOND",         TokenKind::SECOND},
    {"STATUS",         TokenKind::STATUS},
    {"STRING",         TokenKind::STRING},
    {"string",         TokenKind::STRING},
    {"TEST",           TokenKind::TEST},
    {"TRUE",           TokenKind::TRUE_KW},
    {"true",           TokenKind::TRUE_KW},
    {"VERSION",        TokenKind::VERSION},
    {"WITH",           TokenKind::WITH},
};

TokenKind keyword_kind(std::string_view text) {
    auto it = kKeywords.find(text);
    return (it != kKeywords.end()) ? it->second : TokenKind::IDENTIFIER;
}

// ---------------------------------------------------------------------------
// Human-readable names
// ---------------------------------------------------------------------------
std::string_view token_kind_name(TokenKind k) {
    switch (k) {
        case TokenKind::ALLOW:          return "ALLOW";
        case TokenKind::AND:            return "AND";
        case TokenKind::API:            return "API";
        case TokenKind::AS:             return "AS";
        case TokenKind::AUTHENTICATION: return "AUTHENTICATION";
        case TokenKind::BOOLEAN:        return "BOOLEAN";
        case TokenKind::CAN:            return "CAN";
        case TokenKind::DATE:           return "DATE";
        case TokenKind::DAY:            return "DAY";
        case TokenKind::DELETE:         return "DELETE";
        case TokenKind::DENY:           return "DENY";
        case TokenKind::DESCRIPTION:    return "DESCRIPTION";
        case TokenKind::EXPECT:         return "EXPECT";
        case TokenKind::EXTENDS:        return "EXTENDS";
        case TokenKind::FALSE_KW:       return "false";
        case TokenKind::FIELD:          return "FIELD";
        case TokenKind::FOR:            return "FOR";
        case TokenKind::GET:            return "GET";
        case TokenKind::HEAD:           return "HEAD";
        case TokenKind::HOUR:           return "HOUR";
        case TokenKind::IF:             return "IF";
        case TokenKind::IMPORT:         return "IMPORT";
        case TokenKind::INVARIANT:      return "INVARIANT";
        case TokenKind::MINUTE:         return "MINUTE";
        case TokenKind::NOT:            return "NOT";
        case TokenKind::NULL_KW:        return "NULL";
        case TokenKind::NUMBER:         return "NUMBER";
        case TokenKind::OBJECT:         return "OBJECT";
        case TokenKind::ON:             return "ON";
        case TokenKind::OPTIONS:        return "OPTIONS";
        case TokenKind::OR:             return "OR";
        case TokenKind::OWNER:          return "OWNER";
        case TokenKind::PATCH:          return "PATCH";
        case TokenKind::PER:            return "PER";
        case TokenKind::PERMISSIONS:    return "PERMISSIONS";
        case TokenKind::POLICY:         return "POLICY";
        case TokenKind::POST:           return "POST";
        case TokenKind::PUT:            return "PUT";
        case TokenKind::RATE_LIMIT:     return "RATE_LIMIT";
        case TokenKind::REQUEST:        return "REQUEST";
        case TokenKind::REQUIRE:        return "REQUIRE";
        case TokenKind::RESOURCE:       return "RESOURCE";
        case TokenKind::ROLE:           return "ROLE";
        case TokenKind::SECOND:         return "SECOND";
        case TokenKind::STATUS:         return "STATUS";
        case TokenKind::STRING:         return "STRING";
        case TokenKind::TEST:           return "TEST";
        case TokenKind::TRUE_KW:        return "true";
        case TokenKind::VERSION:        return "VERSION";
        case TokenKind::WITH:           return "WITH";
        case TokenKind::IDENTIFIER:     return "identifier";
        case TokenKind::STRING_LITERAL: return "string literal";
        case TokenKind::NUMBER_LITERAL: return "number literal";
        case TokenKind::EQUAL_EQUAL:    return "'=='";
        case TokenKind::NOT_EQUAL:      return "'!='";
        case TokenKind::LESS:           return "'<'";
        case TokenKind::LESS_EQUAL:     return "'<='";
        case TokenKind::GREATER:        return "'>'";
        case TokenKind::GREATER_EQUAL:  return "'>='";
        case TokenKind::LPAREN:         return "'('";
        case TokenKind::RPAREN:         return "')'";
        case TokenKind::LBRACE:         return "'{'";
        case TokenKind::RBRACE:         return "'}'";
        case TokenKind::COMMA:          return "','";
        case TokenKind::DOT:            return "'.'";
        case TokenKind::COLON:          return "':'";
        case TokenKind::SEMICOLON:      return "';'";
        case TokenKind::STAR:           return "'*'";
        case TokenKind::SLASH:          return "'/'";
        case TokenKind::PATH_SEP:       return "'/'";
        case TokenKind::COLON_PARAM:    return "':'";
        case TokenKind::END_OF_FILE:    return "end of file";
        case TokenKind::ERROR:          return "<error>";
    }
    return "unknown";
}

} // namespace safeapi
