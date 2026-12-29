#include <vector>
#include <cstdio>
int main(int c,char**){ std::vector<int> v(3); v.reserve(10); std::printf("%d\n", v[c+4]); std::puts("continued"); }
