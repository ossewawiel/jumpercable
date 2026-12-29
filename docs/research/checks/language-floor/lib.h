#pragma once
#include <string>
#include <variant>
#include <memory>
#include <functional>
namespace t { struct error{std::string code;}; template<class T> class result{ std::variant<T,error> v; public: result(T x):v(std::move(x)){} result(error e):v(std::move(e)){} explicit operator bool()const{return v.index()==0;} const T& operator*()const{return std::get<0>(v);} const error& err()const{return std::get<1>(v);} };
result<std::string> greet(const std::string& n); }
