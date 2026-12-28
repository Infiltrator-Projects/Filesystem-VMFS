# VMFS Common V2 migration

## Offline VMFS3 in version 0.2

The single Common V2 module reads the upstream VMFS3 capture and supports bounded updates on a separate, strictly checked geometry. VMFS3 uses 32-bit direct pointers, 512-byte metadata headers, 2 KiB descriptors, a flat 140-byte directory format and 2048 heartbeat records. Its volume version is 3. The formatter supports 288 MiB to 2 GiB in 4096 byte increments, with whole 256 MiB logical segments and 1 MiB direct data blocks. Limits include 20 regular root files, 63-byte names and 256 MiB per file.

Use only exclusively owned offline images. The module checks inactive heartbeats, identity, directory records and the native FDC and FBB maps before mutation. It publishes replacement descriptors before retiring old references. Explicit recovery checks the full ownership difference against the retired descriptor and rejects unexplained blocks. Active datastores, distributed locking, torn sectors, arbitrary foreign updates, RDM, indirect and subblock writes and multi-extent volumes are outside this profile.

Coverage includes both sector sizes, independent reading of the captured VMFS3 image, debugvmfs readback of formatted images, interrupted publication and the packaged 2 GiB defragmentation workload. ESXi interoperability remains unverified. VMFS5 is recognition-only pending independent media.
