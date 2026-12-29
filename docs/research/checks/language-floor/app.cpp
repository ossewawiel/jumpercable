#include "lib.h"
#include <iostream>
int main(){ auto a=t::greet("house"); auto b=t::greet(""); std::cout<<*a<<" / "<<b.err().code<<"\n"; }
