// Task: choose a component by profile. PetClinic REST does this for its repositories (CFG-02, CTR-02, CTR-03).
//
// Two classes give one interface, and a profile says which one exists. With neither profile active, the application does
// not start: it reports that ClinicService needs an Owners, and that two components give one behind a condition.
#include "sketches/clinic.hpp"

#include <jumper/jumper.hpp>

void repositories(jumper::Registry& app) {
    app.add<clinic::JdbcOwners>(jumper::deps<clinic::Database>{}).as<clinic::Owners>().when(jumper::profile("jdbc"));
    app.add<clinic::MemoryOwners>().as<clinic::Owners>().when(jumper::profile("memory"));
}

void services(jumper::Registry& app) {
    app.add<clinic::ClinicService>(jumper::deps<clinic::Owners, clinic::Pets, clinic::Vets, clinic::Visits>{});
}

// The other modules of the clinic. Each one is a function in its own file.
void pets(jumper::Registry& app);
void vets(jumper::Registry& app);
void visits(jumper::Registry& app);
void database(jumper::Registry& app);

// The profile comes from the settings: jumper.profiles.active=jdbc in application.yaml, JUMPER_PROFILES_ACTIVE=jdbc in
// the environment, or --jumper.profiles.active=jdbc on the command line. A profile also loads application-jdbc.yaml.
int main(int argc, char** argv) { return jumper::run(argc, argv, repositories, services, pets, vets, visits, database); }
