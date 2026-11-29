#include "credit_manager.hpp"

namespace ucie {

CreditManager::CreditManager(int depth) : depth_(depth), available_(depth) {}

bool CreditManager::try_acquire() {
  // Gap: this consumes one abstract message credit, not N granule credits.
  // @need-ids: AOU08_CRD_001, AOU08_CRD_002
  // @need-ids: PROJECT_V05_CRD_001
  if (available_ <= 0) return false;
  --available_;
  ++held_;
  return true;
}

// Allocation only: addressed/encoded grants and saturation are not implemented.
// @need-ids: AOU08_CRD_005, AOU08_CRD_006, AOU08_CRD_007, AOU08_CRD_008
void CreditManager::on_return() {
  if (held_ <= 0) {
    // A return with nothing held creates a credit. Audit reports it
    // unless an injected fault already owns the mismatch.
    ++available_;
    return;
  }
  --held_;
  ++available_;
}

void CreditManager::reinitialize() {
  // Gap: local refill does not implement DISABLED reset plus peer advertisement.
  // @need-ids: AOU08_CRD_009, AOU08_ACT_002
  // @need-ids: PROJECT_V05_CRD_006
  available_ = depth_;
  held_ = 0;
}

void CreditManager::inject_create() {
  ++available_;
  fault_injected_ = true;
}

void CreditManager::inject_lose() {
  if (available_ > 0) --available_;
  fault_injected_ = true;
}

// @need-ids: PROJECT_V05_CRD_001, PROJECT_V05_CRD_004, PROJECT_V08_DIR_008, PROJECT_V08_IDO_005
std::vector<std::string> CreditManager::audit() const {
  std::vector<std::string> problems;
  if (fault_injected_) return problems;
  if (available_ + held_ != depth_) {
    problems.push_back("credit conservation broken: available " + std::to_string(available_) +
                       " + held " + std::to_string(held_) + " != depth " + std::to_string(depth_));
  }
  if (available_ < 0 || held_ < 0) {
    problems.push_back("credit count went negative");
  }
  return problems;
}

}  // namespace ucie
