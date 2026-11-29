UCIe_Specification_rev3p0_ver1p0_final_2025Aug05_public_clean Requirements
==========================================================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: Emergency Shutdown Is Fatal and Ends Only on Reset
   :id: EMG_001
   :status: draft
   :tags: functional;UCIe-3.0;section-8.4.2.2;Emergency-Shutdown

   Emergency Shutdown shall be optional and fatal. It shall require an immediate shutdown of the system-in-package and shall be left only by reset.

   **Source:** document f25ba238-96a7-4a25-b5f7-fa1734557bb5, page 437.
   **Source:** document f25ba238-96a7-4a25-b5f7-fa1734557bb5, page 437.

   **Implementation:**
   - `src/ucie/link_state_machine.cpp:255` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L255>

   **Rationale:**
   The comparison study uses UCIe 3.0 section 8.4.2.2. The model enters Reset, flushes, and then boots the link again so a later transaction in the same campaign can run. That boot is not a UCIe completion. The specification defines no outstanding-transaction log, and the model does not add one.

.. req:: Fast Throttle Starts Disabled and Takes a Configured Action
   :id: FTH_001
   :status: draft
   :tags: functional;UCIe-3.0;section-8.4.2.1;Fast-Throttle

   Fast Throttle shall be disabled at power-on. A Power Management Element whose response capability is enabled shall answer a trigger by taking its configured throttle action.

   **Source:** document f25ba238-96a7-4a25-b5f7-fa1734557bb5, page 420.
   **Source:** document f25ba238-96a7-4a25-b5f7-fa1734557bb5, page 419.

   **Implementation:**
   - `src/sim/world.cpp:1217` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/world.cpp#L1217>

   **Rationale:**
   The comparison study uses this UCIe 3.0 rule. The model multiplies the link rate by a scenario factor and does not drop the flit. That factor is not a UCIe rate, and the trigger and response logs are absent.

.. req:: Priority Sideband Transfers Are Optional and Require Performant Mode
   :id: PSP_001
   :status: draft
   :tags: interface;UCIe-3.0;section-4.1.5.2;PSPT

   An implementation may support Priority Sideband Packet Transfers. When it does, it shall also support Sideband Performant Mode, and it shall support the priority transfers in both directions.

   **Source:** document f25ba238-96a7-4a25-b5f7-fa1734557bb5, page 103.
   **Source:** document f25ba238-96a7-4a25-b5f7-fa1734557bb5, page 103.

   **Implementation:**
   - `src/common/config.hpp:91` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L91>

   **Rationale:**
   The comparison study treats this as a UCIe 3.0 addition. priority_sideband defaults to false. There is no sideband-feature negotiation and no performant-mode handshake.

.. req:: A Priority Packet Interrupts Normal Sideband Traffic
   :id: PSP_002
   :status: draft
   :tags: functional;UCIe-3.0;section-4.1.5.2;PSPT

   When priority transfers are enabled, the transmitter shall interrupt a normal sideband packet to insert a priority packet. A priority packet shall be accepted with no flow-control check at the transmitter.

   **Source:** document f25ba238-96a7-4a25-b5f7-fa1734557bb5, page 104.
   **Source:** document f25ba238-96a7-4a25-b5f7-fa1734557bb5, page 299.

   **Implementation:**
   - `src/ucie/sideband.cpp:14` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/sideband.cpp#L14>

   **Rationale:**
   A priority message uses a shorter fixed latency and does not wait behind queued mainband flits. The model does not interrupt on an 8-UI boundary and does not encode opcodes 11111b and 11110b. The packet carries no AXI transaction. The specification leaves further payload details to a future ECN.
