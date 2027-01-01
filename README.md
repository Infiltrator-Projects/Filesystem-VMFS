# Filesystem-VMFS

## Offline engineering handbook

The [VMFS 3 and 5 handbook](docs/VMFS.pdf) explores **Volume members and file descriptors**. Its 38 pages include a worked image, annotated source, field tables, I/O traces, recovery exercises and a linked index.

The lab pins the provider source at [8e779b547c26](https://github.com/Infiltrator-Projects/Filesystem-VMFS/tree/8e779b547c263798c73ffd1fcb19019e09627806). It exercises the stated geometry. The project’s qualification limits still apply.

Save the original PDF and extract the attached `workshop.zip`. With the Linux development tools listed in the lab, run these commands from the checkout root using a fresh study directory.

```sh
mkdir study
pdfdetach -save 1 -o study/workshop.zip docs/VMFS.pdf
cd study
unzip -q workshop.zip
sh run.sh
python3 construct.py empty
python3 construct.py example
cmp example.img specimen.img
```

The Python constructors use the recorded sector placements for this example. The separate compiled exercise calculates the layout through the formatter. Both work on new regular files without network access. See `START.txt` and `ORIGIN` in the attachment for prerequisites and source revisions.

One of the 32 descriptors stays free for crash-safe replacement. Six describe the root and system files. Newly formatted volumes use the remaining 25 descriptors. Existing v0.2 volumes keep their original directory size and can accommodate 20 regular entries.

## Mandatory original operating-system compatibility

**Modern implementation; original filesystem behaviour; complete native compatibility.** This is a binding engineering requirement for this provider, not a claim that qualification is already complete.

- The authoritative target is the original on-disk format and the original operating system(s) for each supported historical version and variant. Use original specifications, manuals, reference implementations and observed original-system behaviour; a modern driver or utility is an independent oracle, not a substitute for the original system.
- Media created or modified by the Common V2 provider must be recognised and usable by the original system, and original-system media must be usable by the provider. Verify bidirectional creation, reading, writing, modification, remounting and native checking/repair wherever applicable. For non-file formats, apply the equivalent native lifecycle and semantics.
- Preserve native signatures, structures, allocation rules, metadata, names, limits, feature flags, ordering, recovery semantics and variant boundaries. Implement every applicable original feature; do not invent unsupported features or silently substitute another format. Default to the original-compatible profile; later legitimate native variants must be explicitly selected where necessary.
- Better algorithms, caching, memory management, indexing, allocation and defragmentation are encouraged only when their externally observable behaviour and resulting media remain fully compatible. No private on-disk journals, reserved-field markers, proprietary extensions or modernised format semantics. Do not consume reserved space contrary to original rules.
- The production implementation remains the canonical Common V2 shared object; no kernel VFS/FUSE, external formatter or alternate production engine may substitute for it. External implementations may be used as independent test oracles only.
- Qualification must include original-system interoperability on genuine hardware or an authentic original OS running in emulation/virtualisation, including both media origins, native limits and variants, and applicable native recovery/maintenance. Record OS/version, geometry, exact source revision, operations, evidence and limitations. Modern-tool exchange, internal tests, packaging, and publication are separate evidence; none alone establishes original-system parity. Never weaken tests or report unsupported operations as successful.
- Treat any discovered incompatibility as a defect, even after a stable release. Keep implementation completion, original-system interoperability and release status distinct; explicitly record unverified scope and do not claim full compatibility before it is demonstrated.


> **Provider format boundary.** The assigned format family covers VMFS3 and VMFS5 within one provider; VMFS6 belongs to [Filesystem-VMFS6](https://github.com/Infiltrator-Projects/Filesystem-VMFS6). The default format choice is VMFS3. The second choice creates an offline VMFS5 datastore.

## Offline VMFS3 and VMFS5

The single Common V2 module reads the upstream VMFS3 capture and supports bounded updates on a separate, strictly checked geometry. VMFS3 uses 32-bit direct pointers, 512-byte metadata headers, 2 KiB descriptors, a flat 140-byte directory format and 2048 heartbeat records. Its volume version is 3. The formatter supports 288 MiB to 2 GiB in 4096 byte increments, with whole 256 MiB logical segments and 1 MiB direct data blocks. Limits include 25 regular root files, 128-byte names and 256 MiB per file.

Use only exclusively owned offline images. The module checks inactive heartbeats, identity, directory records and the native FDC and FBB maps before mutation. It publishes replacement descriptors before retiring old references. Explicit recovery checks the full ownership difference against the retired descriptor and rejects unexplained blocks. Active datastores, distributed locking, torn sectors, arbitrary foreign updates, RDM, indirect and subblock writes and multi-extent volumes are outside this profile.

Coverage includes both sector sizes, independent reading of the captured VMFS3 image, debugvmfs readback of formatted images, interrupted publication and the packaged 2 GiB defragmentation workload. ESXi interoperability remains unverified. The VMFS5 profile uses an LVM5 device header, a single-device extent table, an FS 14.81 descriptor, 1 MiB file blocks and 8 KiB subblocks. The direct writer only accepts its own verified catalogue geometry. A foreign volume is read-only under an exclusive read host. The independent Git LFS capture in [dissect.vmfs](https://github.com/fox-it/dissect.vmfs/tree/c7d6768060f7351b164e9b8a1ae8dc2254cdf8d6/tests/_data/vmfs) exercises resident files, nested directories and direct payloads. Multi-device volumes, VMFS-L and indirect allocation remain outside this profile.

[VMFS 0.4.0](https://github.com/Infiltrator-Projects/Filesystem-VMFS/releases/tag/v0.4.0) provides the AMD64 DEB and native RUN for both VMFS3 and VMFS5. [GitHub qualification at revision 46552da](https://github.com/Infiltrator-Projects/Filesystem-VMFS/actions/runs/52330677434/job/161848657332) opened the independent VMFS5 capture, checked resident and direct-block contents and walked 100 nested names. It used the original image at 512 bytes per sector and an aligned copy at both 512 and 4096 bytes per sector. Both images retained their expected digests. This establishes read compatibility with those images. Writing the captured datastore and bidirectional ESXi use remain unverified.

[Manual](docs/VMFS.pdf) · [Technical reference](docs/VMFS-TECHNICAL-REFERENCE.md) · [Migration status](MIGRATION_STATUS.md) · [Common V2](https://github.com/Infiltrator-Projects/Libraries)

[Development qualification 46132534251](https://github.com/Infiltrator-Projects/Filesystem-VMFS/actions/runs/46132534251) passed captured VMFS3 namespace, populated structural payload and sanitizer tests. Subsequent changes require exact-revision qualification.
