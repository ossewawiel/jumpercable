// Each of these starters is a library of its own.
#pragma once
#include <jumper/starter.hpp>
namespace starters {
void storage_parts(jumper::Parts&);
void files_parts(jumper::Parts&);
void mail_parts(jumper::Parts&);
void web_parts(jumper::Parts&);
void metrics_parts(jumper::Parts&);
void health_parts(jumper::Parts&);
inline constexpr jumper::Starter storage{"storage", storage_parts};
inline constexpr jumper::Starter files{"files", files_parts};
inline constexpr jumper::Starter mail{"mail", mail_parts};
inline constexpr jumper::Starter web{"web", web_parts};
inline constexpr jumper::Starter metrics{"metrics", metrics_parts};
inline constexpr jumper::Starter health{"health", health_parts};
}
void orders(jumper::Registry&);
void own_store(jumper::Registry&);
