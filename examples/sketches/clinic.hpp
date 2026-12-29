// A few classes in the shape of PetClinic REST, for the sketches that programme section 7 asks for. No jumper header (P-02).
#pragma once
#include <optional>
#include <string>
#include <vector>

namespace clinic {

struct Owner {
    int id = 0;
    std::string first_name;
    std::string last_name;
    std::string telephone;
};

class Database;

class Owners {
public:
    virtual ~Owners() = default;
    virtual std::optional<Owner> find(int id) = 0;
    virtual std::vector<Owner> find_by_last_name(const std::string& last_name) = 0;
    virtual bool remove(int id) = 0;
};
class JdbcOwners : public Owners {
public:
    explicit JdbcOwners(Database& database);
    std::optional<Owner> find(int id) override;
    std::vector<Owner> find_by_last_name(const std::string& last_name) override;
    bool remove(int id) override;
};
class MemoryOwners : public Owners {
public:
    std::optional<Owner> find(int id) override;
    std::vector<Owner> find_by_last_name(const std::string& last_name) override;
    bool remove(int id) override;
};

class Pets;
class Vets;
class Visits;

class ClinicService {
public:
    ClinicService(Owners& owners, Pets& pets, Vets& vets, Visits& visits);
    std::optional<Owner> find_owner(int id);
    bool delete_owner(int id);
};

} // namespace clinic
