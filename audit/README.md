# Tasks source audit

Reviewed the C provider, its public header, TypeScript facade and package map
on December 8, 2026. [report.json](report.json) identifies the Git baseline,
source digests, findings and scope. This is an internal source review,
separate from tests and benchmarks; it does not certify a security sandbox.

The provider validates task requests before starting children. Paths and
arguments reject NUL and unpaired surrogates, and limits bound records and
encoded argument sizes. Per-instance IDs restrict wait and stop operations
to children owned by this provider. Disposal terminates and reaps those
children. The embedding must not independently reap their PIDs.

The execution callback runs directly after fork. The host must remain
single-threaded: in a multithreaded process, post-fork calls are restricted
until exec. See [Linux fork(2)](https://man7.org/linux/man-pages/man2/fork.2.html).
This precondition is documented in the C API; it is not enforced at runtime.

On Linux, the child requests parent-death signaling and checks the expected
parent PID after setup. This is specific to the creating thread and Linux;
see [PR_SET_PDEATHSIG](https://man7.org/linux/man-pages/man2/PR_SET_PDEATHSIG.2const.html).
Other POSIX targets currently guarantee cleanup only through normal disposal.

Open findings cover per-task resource limits, inherited host authority and
these embedding preconditions. The provider supplies no cryptographic or
post-quantum property. Its resolver, execution callback and Tao runtime need
separate review.

The Android host dependency follow-up reviewed `568beb5`.
The shared host resolves app Java classes through the application class
loader on native-created threads. The provider source files matched
their review hashes and the manifest pins match the current cohort.

The SDK follow-up reviewed `75798c2`. The package manifest pins match the
SDK cohort. The existing provider source hashes match the preceding review.

The declaration refresh advances the peer manifest pins for
ziran/host@3e9b517b8be8.

Source follow-up at `11c4411`. Compared tasks.ts with its prior reviewed
fingerprint. The only source change is the import of fixed host or UI
bindings from the canonical core. The called binding, arguments, and
provider implementations are identical.
