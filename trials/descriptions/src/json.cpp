// The only file that knows Glaze. It teaches Glaze one type, the pair of a table and an object, and Glaze never sees a user's type.
#include "common.hpp"

#include <glaze/json.hpp>

namespace jumper::detail {
namespace {

struct failure { std::string where; std::string_view expected; bool secret = false; };

struct target {
    const shape* type;
    void* p;
    const place* here;
    failure* failed;
    bool secret = false;
};

struct options : glz::opts {
    bool validate_skipped = true;  // Also what is ignored must be JSON.
    bool validate_trailing_whitespace = true;
};

}  // namespace
}  // namespace jumper::detail

namespace glz {

template <> struct from<JSON, jumper::detail::target> {
    using target = jumper::detail::target;
    using kind = jumper::kind;

    template <auto Opts> static void op(target& v, is_context auto&& ctx, auto&& it, auto end) {
        if (skip_ws<Opts>(ctx, it, end)) return;
        read<Opts>(v, ctx, it, end);
        if (bool(ctx.error) && v.failed->expected.empty()) *v.failed = {jumper::detail::words(v.here, jumper::detail::camel), v.type->type, v.secret};
    }

    template <auto Opts> static void read(target& v, is_context auto&& ctx, auto&& it, auto end) {
        const jumper::shape& type = *v.type;
        if (jumper::detail::is_number(type.what))
            return jumper::detail::with_number(type.what, v.p, [&](auto& number) { parse<JSON>::op<Opts>(number, ctx, it, end); });
        switch (type.what) {
            case kind::boolean: return parse<JSON>::op<Opts>(*static_cast<bool*>(v.p), ctx, it, end);
            case kind::text: return parse<JSON>::op<Opts>(*static_cast<std::string*>(v.p), ctx, it, end);
            case kind::object: return object<Opts>(v, ctx, it, end);
            case kind::list: return list<Opts>(v, ctx, it, end);
            case kind::optional: {
                if (*it == 'n') {
                    match<"null", Opts>(ctx, it, end);
                    if (!bool(ctx.error)) type.clear(v.p);
                    return;
                }
                target inner{type.inner, type.add(v.p), v.here, v.failed, v.secret};
                return parse<JSON>::op<Opts>(inner, ctx, it, end);
            }
            default: {
                std::string written;
                parse<JSON>::op<Opts>(written, ctx, it, end);
                if (!bool(ctx.error) && !jumper::detail::parse_text(type, v.p, written)) ctx.error = error_code::syntax_error;
            }
        }
    }

    // Most senders keep the order of the fields, so the next one is tried first.
    static const jumper::member* find(std::span<const jumper::member> members, std::size_t& next, std::string_view key) {
        std::string decoded;
        if (key.find('\\') != key.npos) {
            if (glz::read_json(decoded, '"' + std::string(key) + '"')) return nullptr;
            key = decoded;
        }
        for (std::size_t tried = 0; tried < members.size(); ++tried, ++next) {
            if (next >= members.size()) next = 0;
            if (jumper::detail::is_camel_of(key, members[next].name)) return &members[next++];
        }
        return nullptr;
    }

    template <auto Opts> static void object(target& v, is_context auto&& ctx, auto&& it, auto end) {
        if (*it != '{') { ctx.error = error_code::expected_brace; return; }
        if (enter_depth(ctx)) return;
        ++it;
        if (skip_ws<Opts>(ctx, it, end)) return;
        std::size_t next = 0;
        for (bool first = true; *it != '}'; first = false) {
            if (!first && (match_invalid_end<',', Opts>(ctx, it, end) || skip_ws<Opts>(ctx, it, end))) return;
            std::string_view key;  // A view into the body. Glaze leaves escapes in it as they are.
            parse<JSON>::op<Opts>(key, ctx, it, end);
            if (bool(ctx.error) || skip_ws<Opts>(ctx, it, end) || match_invalid_end<':', Opts>(ctx, it, end) || skip_ws<Opts>(ctx, it, end)) return;
            const jumper::member* field = find(v.type->members, next, key);
            if (field) {
                const jumper::detail::place here{v.here, field->name};
                target inner{field->type, field->in(v.p), &here, v.failed, field->secret};
                parse<JSON>::op<Opts>(inner, ctx, it, end);
            } else {
                skip_value<JSON>::op<Opts>(ctx, it, end);  // An unknown field is ignored, as Spring Boot does.
            }
            if (bool(ctx.error) || skip_ws<Opts>(ctx, it, end)) return;
        }
        ++it;
        --ctx.depth;
    }

    template <auto Opts> static void list(target& v, is_context auto&& ctx, auto&& it, auto end) {
        if (*it != '[') { ctx.error = error_code::expected_bracket; return; }
        if (enter_depth(ctx)) return;
        ++it;
        v.type->clear(v.p);
        if (skip_ws<Opts>(ctx, it, end)) return;
        for (std::size_t i = 0; *it != ']'; ++i) {
            if (i > 0 && (match_invalid_end<',', Opts>(ctx, it, end) || skip_ws<Opts>(ctx, it, end))) return;
            const jumper::detail::place here{v.here, {}, i};
            target inner{v.type->inner, v.type->add(v.p), &here, v.failed, v.secret};
            parse<JSON>::op<Opts>(inner, ctx, it, end);
            if (bool(ctx.error) || skip_ws<Opts>(ctx, it, end)) return;
        }
        ++it;
        --ctx.depth;
    }
};

template <> struct to<JSON, jumper::detail::target> {
    using target = jumper::detail::target;
    using kind = jumper::kind;

    template <auto Opts> static void op(const target& v, is_context auto&& ctx, auto&& b, auto&& ix) {
        const jumper::shape& type = *v.type;
        if (v.secret) return serialize<JSON>::op<Opts>(std::string_view{"******"}, ctx, b, ix);
        if (jumper::detail::is_number(type.what))
            return jumper::detail::with_number(type.what, v.p, [&](const auto& number) { serialize<JSON>::op<Opts>(number, ctx, b, ix); });
        switch (type.what) {
            case kind::boolean: return serialize<JSON>::op<Opts>(*static_cast<const bool*>(v.p), ctx, b, ix);
            case kind::text: return serialize<JSON>::op<Opts>(*static_cast<const std::string*>(v.p), ctx, b, ix);
            case kind::object: {
                dump('{', b, ix);
                for (bool first = true; const jumper::member& m : type.members) {
                    if (!first) dump(',', b, ix);
                    first = false;
                    serialize<JSON>::op<Opts>(jumper::detail::camel(m.name), ctx, b, ix);
                    dump(':', b, ix);
                    op<Opts>({m.type, m.in(v.p), nullptr, nullptr, m.secret}, ctx, b, ix);
                    if (bool(ctx.error)) return;
                }
                return dump('}', b, ix);
            }
            case kind::list: {
                dump('[', b, ix);
                for (std::size_t i = 0; i < type.size(v.p); ++i) {
                    if (i > 0) dump(',', b, ix);
                    op<Opts>({type.inner, type.at(v.p, i), nullptr, nullptr}, ctx, b, ix);
                    if (bool(ctx.error)) return;
                }
                return dump(']', b, ix);
            }
            case kind::optional:
                if (type.size(v.p) == 0) return dump(std::string_view{"null"}, b, ix);
                return op<Opts>({type.inner, type.at(v.p, 0), nullptr, nullptr}, ctx, b, ix);
            default: return serialize<JSON>::op<Opts>(jumper::detail::print_text(type, v.p), ctx, b, ix);
        }
    }
};

}  // namespace glz

namespace jumper::detail {

std::vector<fault> read_json(const shape& type, void* object, const std::string& body) {
    failure failed;
    target root{&type, object, nullptr, &failed};
    const auto error = glz::read<options{}>(root, body);
    if (error) return {{failed.where, "", "body, byte " + std::to_string(error.count), failed.expected.empty() ? "JSON" : "JSON that fits " + std::string(failed.expected)}};
    std::vector<fault> faults;
    check_rules(type, object, nullptr, camel, "body", false, faults);
    return faults;
}

std::string write_json(const shape& type, const void* object) {
    std::string out;
    if (glz::write<glz::opts{}>(target{&type, const_cast<void*>(object), nullptr, nullptr}, out)) out.clear();
    return out;
}

}  // namespace jumper::detail
