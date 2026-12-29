#ifdef INC_FIRST
#include <string>
#include <vector>
#include <cstdio>
#endif
import kit;
#ifdef INC_AFTER
#include <string>
#include <vector>
#include <cstdio>
#endif
#ifdef HDR_AFTER
#include "lib/kit.hpp"
#include <cstdio>
#endif
#ifdef USE_MACRO
#include <cstdio>
const char* t = KIT_TAG;
#endif
int main(){ auto v = kit::make(); std::printf("%zu %s\n", v.size(), v[0].name.c_str()); }
