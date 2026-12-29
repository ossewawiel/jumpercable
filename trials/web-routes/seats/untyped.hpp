// A class whose object comes from untyped.cpp, which is compiled without run-time type information.
#pragma once
struct Untyped {
    virtual ~Untyped() = default;
    virtual int number() { return 1; }
};
Untyped& untyped();
