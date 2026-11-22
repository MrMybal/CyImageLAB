#pragma once

#include "services.hpp"

#include <atomic>

namespace cyimagelab::app {

struct VisionProvider {
    std::string id, label, endpoint, credential_env;
    bool credential_required = false;
};

struct VisionSettings {
    VisionProvider provider;
    std::string model, endpoint, prompt, credential_env;
    bool french = false;
};

class VisionCancellation {
public:
    void cancel() const { flag_->store(true); }
    [[nodiscard]] bool cancelled() const { return flag_->load(); }

private:
    std::shared_ptr<std::atomic_bool> flag_ = std::make_shared<std::atomic_bool>(false);
};

[[nodiscard]] std::vector<VisionProvider> vision_providers();
[[nodiscard]] AnalysisResult describe_image(const AppConfig&, const Pixels&, const VisionSettings&,
                                            const VisionCancellation&);

} // namespace cyimagelab::app
