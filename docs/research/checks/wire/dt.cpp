struct A{ template<class S> int f(this S&& s){ return s.x; } }; struct B:A{ int x=3; }; int main(){ return B{}.f()-3; }
