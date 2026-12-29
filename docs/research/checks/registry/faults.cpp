#include "reg.hpp"
struct Clock { ~Clock() { std::puts("~Clock"); } };
struct Repo { Clock& c; explicit Repo(Clock& c) : c(c) {} ~Repo() { std::puts("~Repo"); } };
struct Mail {}; struct Audit { explicit Audit(Mail&) {} };
struct B; struct A { explicit A(B&) {} }; struct B { explicit B(A&) {} };
struct Json {}; struct Web { explicit Web(Json&) {} };
int main() {
    { rg::registry r; r.add<Repo>(rg::deps<Clock>{}); r.add<Clock>(); auto e = r.check(); std::printf("ok faults=%zu\n", e.size()); r.build(); std::printf("same=%d\n", &r.get<Repo>().c == &r.get<Clock>()); }
    rg::registry r;
    r.add<Audit>(rg::deps<Mail>{});
    r.add<A>(rg::deps<B>{}); r.add<B>(rg::deps<A>{});
    r.add<Json>(); r.add<Json>(); r.add<Web>(rg::deps<Json>{});
    for (auto& s : r.check()) std::puts(s.c_str());
    rg::registry d; d.add<Json>({}, true); d.add<Json>(); d.add<Web>(rg::deps<Json>{});
    std::printf("user replaces default: faults=%zu\n", d.check().size());
#ifdef BAD
    r.add<Repo>(rg::deps<Mail>{});
#endif
}
