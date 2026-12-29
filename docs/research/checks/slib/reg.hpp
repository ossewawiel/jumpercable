#include <vector>
#include <string>
inline std::vector<std::string>& registry(){ static std::vector<std::string> r; return r; }
struct registrar { explicit registrar(const char* n){ registry().push_back(n); } };
