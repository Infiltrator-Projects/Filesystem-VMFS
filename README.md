# Filesystem-VMFS

> **Provider format boundary.** The assigned format family covers VMFS3 and VMFS5 within one provider; VMFS6 belongs to [Filesystem-VMFS6](https://github.com/Infiltrator-Projects/Filesystem-VMFS6). Current VMFS3 namespace read support and VMFS5 recognition-only status are distinct from the intended family scope.

Independent native Common V2 offline reader development. VMFS3 32-bit direct block IDs and flat directory records. The reader bootstraps the actual FDC and FBB metadata files, reconstructs file-block allocation and reconciles descriptor identities before serving CORE stat/list/read. Only bounded single-extent direct file blocks and inline content are implemented; subblock and indirect schemes, RDM, multi-extent, locked metadata, mutation and recovery are refused. The captured upstream VMFS3 image is a mandatory independent namespace qualification; VMFS5 is recognition-only pending independent media. No physical BOOT or kernel qualification. [v0.1.1 runtime release](https://github.com/Infiltrator-Projects/Filesystem-VMFS/releases/tag/v0.1.1) is published with the amd64 DEB and native RUN. Published release scope is distinct from subsequent main-branch changes and further qualification. VMFS5 mounts are refused pending genuine independent media. The v0.0.1 PDF-only release remains immutable.

[Manual](docs/VMFS.pdf) · [Technical reference](docs/VMFS-TECHNICAL-REFERENCE.md) · [Migration status](MIGRATION_STATUS.md) · [Common V2](https://github.com/Infiltrator-Projects/Libraries)

[Development qualification 46132534251](https://github.com/Infiltrator-Projects/Filesystem-VMFS/actions/runs/46132534251) passed captured VMFS3 namespace, populated structural payload and sanitizer tests. Subsequent changes require exact-revision qualification.
