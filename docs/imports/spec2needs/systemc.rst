SystemC IEEE 1666-2023 Requirements
===================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: A Zero-Time notify Creates a Delta Notification
   :id: EVT_001
   :status: draft
   :tags: functional;IEEE-1666-2023;event;scheduler;5.10.6;4.3.2

   A call to sc_event::notify with a zero time argument shall create a delta notification: processes sensitive to the event become runnable in the next evaluation phase, not in the current one.

   **Need:** `EVT_001 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=EVT_001>`__

   **Source:** `page 127 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=127>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=127>`__).
   **Source:** `page 40 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=40>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=40>`__).

   **Rationale:**
   IEEE 1666-2023 4.3.2.1 and 5.10.6. The model signals state changes with notify(SC_ZERO_TIME) so a waiter sees the change after the notifier has yielded; immediate notification can introduce non-deterministic behaviour (5.10.6 NOTE 2).

   **Acceptance Criteria:**

   - Model events are notified with SC_ZERO_TIME, not with an empty argument list.
   - A process woken by such a notification runs in the following delta cycle.

.. req:: wait on an Event List or a Time Resumes on the First Trigger
   :id: EVT_002
   :status: draft
   :tags: functional;IEEE-1666-2023;event;wait;5.2.18

   A thread waiting on an event or-list shall resume when any one of the listed events is notified. A thread waiting on a time shall resume after that time has elapsed, relative to the call.

   **Need:** `EVT_002 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=EVT_002>`__

   **Source:** `page 79 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=79>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=79>`__).
   **Source:** `page 79 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=79>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=79>`__).

   **Rationale:**
   IEEE 1666-2023 5.2.18. The bounded queue waits on data-or-flush and space-or-flush; the campaign waits on quiescence-or-watchdog; the watchdog waits on a fixed timeout.

   **Acceptance Criteria:**

   - A flush wakes a blocked queue push or pop even without data or space.
   - The simulation watchdog fires after sim_timeout_ns of simulated time.

.. req:: Register Thread Processes with SC_THREAD in the Module Constructor
   :id: PRC_001
   :status: draft
   :tags: constraint;IEEE-1666-2023;process;module;5.2.8

   Each unspawned thread process shall be created by invoking SC_THREAD in the module constructor (or a callback permitted by the standard) with the name of a member function of that module. The member function shall return void and take no arguments.

   **Need:** `PRC_001 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=PRC_001>`__

   **Source:** `page 68 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=68>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=68>`__).
   **Source:** `page 68 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=68>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=68>`__).

   **Rationale:**
   IEEE 1666-2023 5.2.8. SC_THREAD is the only way to create an unspawned thread process.

   **Acceptance Criteria:**

   - Every SC_THREAD invocation is in a module constructor.
   - Every function passed to SC_THREAD is a void member function without parameters.

.. req:: Call wait Only from a Thread Process
   :id: PRC_002
   :status: draft
   :tags: constraint;IEEE-1666-2023;process;wait;5.2.11;5.2.18

   Function wait shall be called only from a thread or clocked thread process, directly or through functions it calls. It shall not be called from a method process.

   **Need:** `PRC_002 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=PRC_002>`__

   **Source:** `page 70 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=70>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=70>`__).
   **Source:** `page 78 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=78>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=78>`__).

   **Rationale:**
   IEEE 1666-2023 5.2.11 and 5.2.18. Blocking helpers such as the bounded queue suspend the calling process and are only valid when that caller is a thread process.

   **Acceptance Criteria:**

   - Functions that call wait are reached only from processes registered with SC_THREAD.
   - The model creates no method process that calls wait.

.. req:: Re-throw a Caught sc_unwind_exception
   :id: PRC_003
   :status: draft
   :tags: constraint;IEEE-1666-2023;process;exception;5.6.6.7

   A process that catches sc_unwind_exception shall re-throw it so the kernel can complete the kill or reset. A broader catch handler shall not swallow it.

   **Need:** `PRC_003 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=PRC_003>`__

   **Source:** `page 109 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=109>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=109>`__).

   **Rationale:**
   IEEE 1666-2023 5.6.6.7. A process body that catches std::exception would otherwise catch the unwind exception, because sc_unwind_exception derives from std::exception.

   **Acceptance Criteria:**

   - Every catch of std::exception inside a process body is preceded by a catch of sc_unwind_exception that re-throws.

.. req:: sc_start Is Called Only from sc_main and Runs Until No Activity Remains
   :id: SIM_001
   :status: draft
   :tags: functional;IEEE-1666-2023;simulation;scheduler;4.3.4.2

   The application shall call sc_start only from sc_main. Called without arguments, sc_start shall run the scheduler until no activity remains, unless sc_stop or sc_pause is called or an exception is thrown.

   **Need:** `SIM_001 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=SIM_001>`__

   **Source:** `page 46 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=46>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=46>`__).
   **Source:** `page 46 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=46>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=46>`__).

   **Rationale:**
   IEEE 1666-2023 sc_start semantics. Each simulator entry point runs one simulation with a single argument-less sc_start.

   **Acceptance Criteria:**

   - sc_start appears only in sc_main.
   - Each sc_main calls sc_start without arguments exactly once.

.. req:: sc_stop Ends the Simulation and sc_start Is Not Called Again
   :id: SIM_002
   :status: draft
   :tags: functional;IEEE-1666-2023;simulation;sc_stop;4.6.4

   A process that ends the run shall call sc_stop. With the default stop mode SC_STOP_FINISH_DELTA the scheduler completes the current evaluation and update phases and then halts. The application shall not call sc_start after sc_stop.

   **Need:** `SIM_002 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=SIM_002>`__

   **Source:** `page 55 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=55>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=55>`__).
   **Source:** `page 55 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=55>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=55>`__).

   **Rationale:**
   IEEE 1666-2023 4.6.4. The campaign thread stops the run once results are collected, even while other threads still wait on timers.

   **Acceptance Criteria:**

   - The run halts after the process that called sc_stop yields.
   - No code path calls sc_start after sc_stop.

.. req:: sc_time_stamp Returns the Current Simulation Time
   :id: SIM_003
   :status: draft
   :tags: functional;IEEE-1666-2023;time;4.6.5

   Measurements of simulated waiting time shall use sc_time_stamp, which returns the current simulation time and returns zero during elaboration and initialization.

   **Need:** `SIM_003 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=SIM_003>`__

   **Source:** `page 55 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=55>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=55>`__).

   **Rationale:**
   IEEE 1666-2023 4.6.5. The bounded queue measures how long a push was blocked as the difference of two sc_time_stamp values.

   **Acceptance Criteria:**

   - Blocked push time equals the simulated time between the start of the push and the moment space became available.

.. req:: Set the Time Resolution Once, During Elaboration, Before Any Non-Zero Time
   :id: TIM_001
   :status: draft
   :tags: constraint;IEEE-1666-2023;time;elaboration;5.11.5

   The application shall call sc_set_time_resolution at most once, only during elaboration, and before any sc_time object with a non-zero value is constructed. The argument shall be positive and a power of 10.

   **Need:** `TIM_001 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TIM_001>`__

   **Source:** `page 131 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=131>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=131>`__).
   **Source:** `page 38 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=38>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=38>`__).

   **Rationale:**
   IEEE 1666-2023 4.2.5 and 5.11.5. Every sc_time shares one global resolution; handshake and buffer waits in the simulator are multiples of it.

   **Acceptance Criteria:**

   - sc_set_time_resolution is called once in sc_main, before configuration and module construction create any non-zero sc_time.
   - The resolution is a power of 10 (1 ps).

.. req:: b_transport May Wait and Completes the Transaction on Return
   :id: TLM_001
   :status: draft
   :tags: interface;IEEE-1666-2023;tlm;b_transport;11.2.2.4

   An implementation of b_transport may call wait, directly or indirectly. The call to b_transport marks the first timing point of the transaction and the return marks the final timing point, so the transaction is complete when b_transport returns.

   **Need:** `TLM_001 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TLM_001>`__

   **Source:** `page 455 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=455>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=455>`__).
   **Source:** `page 455 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=455>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=455>`__).

   **Rationale:**
   IEEE 1666-2023 11.2.2.4. The AXI-over-UCIe bridge carries each blocking transaction over the timed link model, so its b_transport waits until the transaction has a final fate and only then returns.

   **Acceptance Criteria:**

   - b_transport synchronises the annotated delay and returns only after the transaction is finished.
   - The response status and data are final when b_transport returns.

.. req:: The Target Sets TLM_OK_RESPONSE Only on Success, Otherwise a Standard Error Response
   :id: TLM_002
   :status: draft
   :tags: interface;IEEE-1666-2023;tlm;generic-payload;response-status;14.17

   A component acting as target shall set the response status to TLM_OK_RESPONSE if it executed the command successfully. Otherwise it shall set one of the standard error responses of Table 56, chosen by the cause of the error.

   **Need:** `TLM_002 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TLM_002>`__

   **Source:** `page 513 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=513>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=513>`__).

   **Rationale:**
   IEEE 1666-2023 14.17. Towards its initiator the bridge acts as the target. It reports OKAY/EXOKAY as TLM_OK_RESPONSE, DECERR as TLM_ADDRESS_ERROR_RESPONSE, and SLVERR, local errors and transactions without a response as error responses, never as OK.

   **Acceptance Criteria:**

   - A transaction without an AXI response completes with an error response status, not TLM_OK_RESPONSE.
   - Requests the bridge cannot carry are answered with the error response matching the cause.

.. req:: Byte Enables Mask Writes and Reads and Repeat over the Data Array
   :id: TLM_003
   :status: draft
   :tags: interface;IEEE-1666-2023;tlm;generic-payload;byte-enable;14.13;14.14

   If the byte enable pointer is non-null, the target shall implement the byte enable semantics or generate a standard error response. On a write, disabled bytes shall have no effect; on a read, disabled bytes of the data array shall not be modified. The byte enable for data array index i is the element i % byte_enable_length.

   **Need:** `TLM_003 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TLM_003>`__

   **Source:** `page 511 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=511>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=511>`__).
   **Source:** `page 511 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=511>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=511>`__).
   **Source:** `page 511 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=511>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=511>`__).

   **Rationale:**
   IEEE 1666-2023 14.13 and 14.14. The bridge converts TLM byte enables into AXI write strobes and back, so a byte that is disabled at the initiator is neither written at the far-side target nor overwritten in the initiator's read buffer.

   **Acceptance Criteria:**

   - A disabled write byte produces a cleared WSTRB bit and a disabled byte enable at the far-side target.
   - A disabled read byte is left unchanged in the initiator's data array.
   - A short byte enable pattern is applied repeatedly.

.. req:: An Unsupported Streaming Width Gets a Burst Error Response
   :id: TLM_004
   :status: draft
   :tags: interface;IEEE-1666-2023;tlm;generic-payload;streaming-width;14.15

   If the target is unable to execute the transaction with the given streaming width, it shall generate a standard error response; the recommended status is TLM_BURST_ERROR_RESPONSE.

   **Need:** `TLM_004 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TLM_004>`__

   **Source:** `page 512 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=512>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=512>`__).

   **Rationale:**
   IEEE 1666-2023 14.15. The AoU 0.8 Basic Profile carries INCR bursts only, so the bridge refuses streaming transactions instead of silently carrying them as incrementing bursts.

   **Acceptance Criteria:**

   - A transaction whose streaming width is below its data length is answered with TLM_BURST_ERROR_RESPONSE.
   - Such a transaction never reaches the far-side target.

.. req:: Response Exclusion: No New BEGIN_RESP Before END_RESP of the Previous Response
   :id: TLM_005
   :status: draft
   :tags: interface;IEEE-1666-2023;tlm;base-protocol;nb_transport;15.2.6

   For the base protocol, a target or interconnect component shall not send BEGIN_RESP for a new transaction through a given socket until it has received END_RESP for the immediately preceding transaction, or the previous transaction was completed over that hop by returning TLM_COMPLETED.

   **Need:** `TLM_005 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TLM_005>`__

   **Source:** `page 542 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=542>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=542>`__).

   **Rationale:**
   IEEE 1666-2023 15.2.6. The bridge accepts several non-blocking requests at once and returns their responses one at a time on the backward path.

   **Acceptance Criteria:**

   - With several transactions in flight, the bridge sends the next BEGIN_RESP only after END_RESP or TLM_COMPLETED for the previous one.

.. req:: Use Only Permitted Base-Protocol Phase Transitions
   :id: TLM_006
   :status: draft
   :tags: interface;IEEE-1666-2023;tlm;base-protocol;phase;15.2.4

   Phase transitions over a hop shall follow Table 57 of the base protocol, for example answering BEGIN_REQ on the forward path with END_REQ and TLM_UPDATED, and answering END_RESP with TLM_COMPLETED. An illegal or out-of-order phase transition is an error on the part of the sender.

   **Need:** `TLM_006 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TLM_006>`__

   **Source:** `page 536 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=536>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=536>`__).
   **Source:** `page 536 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=536>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=536>`__).

   **Rationale:**
   IEEE 1666-2023 15.2.3 and 15.2.4. The bridge's nb_transport_fw and backward-path responder implement the target side of the base protocol.

   **Acceptance Criteria:**

   - BEGIN_REQ is answered with END_REQ and TLM_UPDATED.
   - END_RESP is answered with TLM_COMPLETED.
   - Any other forward phase is reported as an error.

.. req:: Pair Every acquire of a Non-Blocking Transaction with a release
   :id: TLM_007
   :status: draft
   :tags: interface;IEEE-1666-2023;tlm;memory-manager;nb_transport;15.2.3

   A transaction object passed to nb_transport shall have a memory manager. Any component that calls acquire on a generic payload transaction object should call release at or before the completion of the transaction.

   **Need:** `TLM_007 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TLM_007>`__

   **Source:** `page 536 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=536>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=536>`__).

   **Rationale:**
   IEEE 1666-2023 15.2.3 and 14.5. The bridge keeps non-blocking payloads across many delta cycles while the link carries them, so it holds a reference and drops it after the response phase ends.

   **Acceptance Criteria:**

   - Each acquired non-blocking payload is released exactly once after its response phase ends.
   - The initiator's memory manager is balanced at the end of the simulation.

.. req:: Clear Own Extensions Before Returning from b_transport Without a Memory Manager
   :id: TLM_008
   :status: draft
   :tags: interface;IEEE-1666-2023;tlm;extension;14.5

   In the absence of a memory manager, the component that allocates or sets an extension should delete or clear that extension before returning control from b_transport, get_direct_mem_ptr or transport_dbg.

   **Need:** `TLM_008 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TLM_008>`__

   **Source:** `page 503 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=503>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=503>`__).

   **Rationale:**
   IEEE 1666-2023 14.5. The bridge builds the far-side payload on its own stack, attaches the AXI extension and calls b_transport on the far-side target; the extension must not outlive that call.

   **Acceptance Criteria:**

   - The AXI extension on the far-side payload is cleared on every exit from the far-side call, including exceptions.

.. req:: Forward Debug Transactions Along the Forward Path
   :id: TLM_009
   :status: draft
   :tags: interface;IEEE-1666-2023;tlm;debug-transport;11.4

   An interconnect component passing a debug transaction along the forward path should decode and, where necessary, modify the address exactly as it would for the transport interface of the same socket.

   **Need:** `TLM_009 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?need=TLM_009>`__

   **Source:** `page 480 <https://spec2needs.nuvus.de/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d?page=480>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/b9c79618-cc87-4e67-a721-c77f3a5e535d/documents/028b7e88-91d1-4793-bbd1-c2fdcb5600f1/file#page=480>`__).

   **Rationale:**
   IEEE 1666-2023 11.4. The bridge does not translate addresses on the transport path, so it forwards transport_dbg to the far-side target unchanged and without simulated time or link effects.

   **Acceptance Criteria:**

   - transport_dbg reaches the far-side target with the original address and returns its byte count.
