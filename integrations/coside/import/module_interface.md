# Module interface (for symbol creation / header import)

This is a description for a person or tool creating the COSIDE symbol. It is
not a COSIDE file format.

```
module      nuvus::aou::AxiOverUcieBridge          (sc_core::sc_module)
header      nuvus/aou/axi_over_ucie_bridge.hpp
library     nuvus_aou_bridge   (+ ucie_system, ucie_core when static)  + systemc
defines     NUVUS_AOU_TLM_BUSWIDTH=<n>   (default 32)
constructor AxiOverUcieBridge(sc_core::sc_module_name name,
                              const nuvus::aou::BridgeConfig& config = {})

port  target_socket      tlm::tlm_target_socket<NUVUS_AOU_TLM_BUSWIDTH>     in   (AXI/TLM from the initiator)
port  initiator_socket   tlm::tlm_initiator_socket<NUVUS_AOU_TLM_BUSWIDTH>  out  (AXI/TLM to the far-side target)
```

No signal ports, no clock or reset ports (the model is internally timed from
`link.clock_period_ns`). No `sc_main`.

## Parameter wrapper template

If the symbol must carry scalar parameters, a thin wrapper keeps the bridge
unchanged (example, adapt names and types to what COSIDE generates):

```cpp
#include "nuvus/aou/axi_over_ucie_bridge.hpp"

class NuvusAouBridgeSymbol : public sc_core::sc_module {
 public:
  nuvus::aou::AxiOverUcieBridge bridge;
  NuvusAouBridgeSymbol(sc_core::sc_module_name name, unsigned data_bytes = 32,
                       bool local_slverr = true, double timeout_ns = 0,
                       unsigned long long seed = 1, std::string model_yaml = "",
                       std::string fault_scenario = "")
      : sc_module(name), bridge("bridge", make(data_bytes, local_slverr, timeout_ns, seed,
                                               model_yaml, fault_scenario)) {}
  // Expose bridge.target_socket / bridge.initiator_socket on the symbol, or
  // bind through hierarchical sockets if COSIDE needs ports on this level.
 private:
  static nuvus::aou::BridgeConfig make(unsigned data_bytes, bool local_slverr, double timeout_ns,
                                       unsigned long long seed, const std::string& yaml,
                                       const std::string& scenario) {
    nuvus::aou::BridgeConfig c;
    c.axi.data_bytes = data_bytes;
    if (local_slverr) c.recovery.policy = nuvus::aou::RecoveryPolicy::LocalSlverr;
    c.timeout.enabled = timeout_ns > 0;
    if (timeout_ns > 0) c.timeout.timeout_ns = timeout_ns;
    c.faults.seed = seed;
    c.model_yaml = yaml;
    c.faults.scenario_file = scenario;
    return c;
  }
};
```

This wrapper is not compiled or tested in this repository.
