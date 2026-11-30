# Filesystem-OMFS

[v0.1.1 runtime release](https://github.com/Infiltrator-Projects/Filesystem-OMFS/releases/tag/v0.1.1) is published with the amd64 DEB and native RUN. Published release scope is distinct from subsequent main-branch changes and further qualification.

## 1. Purpose and format scope

Optimised MPEG File System (OMFS). This repository is the designated independent implementation home for InfiltratorOS. **Independent native read-only Common V2 development provider.**

## 2. On-disk architecture and invariants

Superblock, object records, allocation bitmap, namespace, extent chains and checksums determine file layout. Verify object identity, extent bounds and chain termination before trusting file data. The current native reader implements a bounded subset of these invariants; full mutation and recovery are not yet implemented.

## 3. Common V2 implementation and capabilities

The native engine in [omfs.c](native/filesystems/omfs/omfs.c) validates bitmap-backed geometry, metadata CRC/XOR, nested directories, extent chains and continuation tables. Its descriptor exports CORE probe, mount/unmount, stat, list and read; VOLUME query and label read; and ALLOCATION map from the validated bitmap. Hosted and freestanding profiles share the native engine and use bounded partition-relative host I/O. No format, mutation, repair or defragmentation operation is advertised.

## 4. Integrity, mutation, allocation and recovery

Mutation, formatting, check/repair and DEFRAG map/plan/execute/verify/recover require format-specific allocation and ordering invariants, exclusive writable host access and demonstrated interruption recovery. Until qualified, reject them before writing. Preserve native disk semantics and do not add a kernel or FUSE fallback as an alternative filesystem authority.

## 5. Build, installation and release

With the CI-pinned Common headers available, `make carrier` produces the hosted carrier with embedded freestanding ELF, and `make check` exercises both profiles. The intended installation is `/System/Filesystems/OMFS.so` and `/System/Resources/Documentation/Filesystem-OMFS.pdf`. The release policy is a portable amd64 DEB and CPU-native source-first RUN plus GitHub's automatic source archive. The presence of development build targets is not proof of a published runtime package.

## 6. Qualification and limitations

Hosted and firmware readers passed recorded sanitizer and independent formatter media tests in [run 45947512074](https://github.com/Infiltrator-Projects/Filesystem-OMFS/actions/runs/45947512074). The test-only oracle is not a production dependency. Mirror recovery, bitmapless ReplayTV, global ownership reconciliation, formatting, mutation, relocation, signed BOOT and production release qualification remain outstanding; see the migration record.

## 7. Technical references and provenance

- [Technical reference (PDF)](docs/OMFS.pdf) — original-format technical reference as one integrated manual and [PDF stream source](docs/OMFS.pdfstreams); not an operational manual.

- [Pinned central source baseline](https://github.com/Infiltrator-Projects/Filesystems/tree/101026021d9088d80b7f0f472d9061f0e2c688a3/native/filesystems/omfs)
- [Native design](native/filesystems/omfs/DESIGN.md)
- [Migration and qualification plan](MIGRATION_STATUS.md)
- [Original-format reference source](docs/OMFS.pdfstreams) and [PDF](docs/OMFS.pdf)
- [Project philosophy](docs/PHILOSOPHY.md)
- [Common ABI](https://github.com/Infiltrator-Projects/Libraries)

Preserve inherited notices and licences on source extraction; new project-authored code uses GPL-3.0-or-later. The [technical reference](docs/OMFS-TECHNICAL-REFERENCE.md) expands original-format research. Production installation and release evidence must be checked separately. Central code or test results are not evidence of an independent provider.
