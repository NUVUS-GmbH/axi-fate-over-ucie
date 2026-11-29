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
