#include "dev.h"

namespace dev {

static const std::string github_url = "https://github.com/ibnuyasir";
static const std::string developer = "Kurtovic | куртовић";

const std::string& github() {
    return github_url;
}

const std::string& dev_name() {
    return developer;
}

} // namespace dev