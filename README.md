# Filesystem-OMFS

## Offline engineering handbook

The [OMFS handbook](docs/OMFS.pdf) explores **Mirrored records and hashed directories**. Its 36 pages include a worked image, annotated source, field tables, I/O traces, recovery exercises and a linked index.

The lab pins the provider source at [f45f99862386](https://github.com/Infiltrator-Projects/Filesystem-OMFS/tree/f45f99862386d896614e59c0f23df7ac1856abb4). It exercises the stated geometry. The project’s qualification limits still apply.

Save the original PDF and extract the attached `workshop.zip`. With the Linux development tools listed in the lab, run these commands from the checkout root using a fresh study directory.

```sh
mkdir study
pdfdetach -save 1 -o study/workshop.zip docs/OMFS.pdf
cd study
unzip -q workshop.zip
sh run.sh
python3 construct.py empty
python3 construct.py example
cmp example.img specimen.img
```

The Python constructors use the recorded sector placements for this example. The separate compiled exercise calculates the layout through the formatter. Both work on new regular files without network access. See `START.txt` and `ORIGIN` in the attachment for prerequisites and source revisions.

## Mandatory original operating-system compatibility

**Modern implementation; original filesystem behaviour; complete native compatibility.** This is a binding engineering requirement for this provider, not a claim that qualification is already complete.

- The authoritative target is the original on-disk format and the original operating system(s) for each supported historical version and variant. Use original specifications, manuals, reference implementations and observed original-system behaviour; a modern driver or utility is an independent oracle, not a substitute for the original system.
- Media created or modified by the Common V2 provider must be recognised and usable by the original system, and original-system media must be usable by the provider. Verify bidirectional creation, reading, writing, modification, remounting and native checking/repair wherever applicable. For non-file formats, apply the equivalent native lifecycle and semantics.
- Preserve native signatures, structures, allocation rules, metadata, names, limits, feature flags, ordering, recovery semantics and variant boundaries. Implement every applicable original feature; do not invent unsupported features or silently substitute another format. Default to the original-compatible profile; later legitimate native variants must be explicitly selected where necessary.
- Better algorithms, caching, memory management, indexing, allocation and defragmentation are encouraged only when their externally observable behaviour and resulting media remain fully compatible. No private on-disk journals, reserved-field markers, proprietary extensions or modernised format semantics. Do not consume reserved space contrary to original rules.
- The production implementation remains the canonical Common V2 shared object; no kernel VFS/FUSE, external formatter or alternate production engine may substitute for it. External implementations may be used as independent test oracles only.
- Qualification must include original-system interoperability on genuine hardware or an authentic original OS running in emulation/virtualisation, including both media origins, native limits and variants, and applicable native recovery/maintenance. Record OS/version, exact source revision, geometry, operations, evidence and limitations. Modern-tool exchange, internal tests, packaging, and publication are separate evidence; none alone establishes original-system parity. Never weaken tests or report unsupported operations as successful.
- Treat any discovered incompatibility as a defect, even after a stable release. Keep implementation completion, original-system interoperability and release status distinct; explicitly record unverified scope and do not claim full compatibility before it is demonstrated.


[v0.1.1 runtime release](https://github.com/Infiltrator-Projects/Filesystem-OMFS/releases/tag/v0.1.1) is published with the amd64 DEB and native RUN. Published release scope is distinct from subsequent main-branch changes and further qualification.

## 1. Purpose and format scope

Optimised MPEG File System (OMFS). This repository is the designated independent implementation home for InfiltratorOS. **Independent native Common V2 development provider.**

## 2. On-disk architecture and invariants

Superblock, object records, allocation bitmap, namespace, extent chains and checksums determine file layout. Verify object identity, extent bounds and chain termination before trusting file data. The current native reader implements a bounded subset of these invariants; full mutation and recovery are not yet implemented.

## 3. Common V2 implementation and capabilities

The native engine in [omfs.c](native/filesystems/omfs/omfs.c) validates bitmap-backed geometry, metadata CRC/XOR, nested directories, extent chains and continuation tables. The same shared object supports file reads, allocation and extent maps, and native offline updates. The [offline editor](native/filesystems/omfs/offline.h) supports 4 KiB data blocks, 2 KiB mirrored inodes on 512-byte devices and 4 KiB mirrored inodes on 4Kn devices, cluster size one and a single root directory. It formats 8 MiB through 64 GiB, creates, writes, renames, resizes and removes regular files and relocates them with either ordinary or 10% growth placement. The editor requires exclusive durable access. Nested directories, continuation tables and other allocation geometries remain read-only.

The editor accepts at most 4096 root files, printable ASCII names of 1 to 255 bytes and up to 97 or 225 inline runs per file for 2 KiB or 4 KiB system blocks respectively. A write needs spare blocks for every changed data block. Explicit recovery compares two independently validated directory trees against the on-disk bitmap. A single mismatched record can be reconciled only when exactly one tree accounts for all allocated blocks. An ambiguous or torn state fails closed. Original appliance round trips remain unverified.

## 4. Integrity, mutation, allocation and recovery

Mutation, formatting, check/repair and DEFRAG map/plan/execute/verify/recover require format-specific allocation and ordering invariants, exclusive writable host access and demonstrated interruption recovery. Until qualified, reject them before writing. Preserve native disk semantics and do not add a kernel or FUSE fallback as an alternative filesystem authority.

## 5. Build, installation and release

With the CI-pinned Common headers available, `make carrier` produces the hosted carrier with embedded freestanding ELF, and `make check` exercises both profiles. The intended installation is `/System/Libraries/Filesystems/OMFS.so` and `/System/Resources/Manuals/Filesystems/OMFS.pdf`. The release policy is a portable amd64 DEB and CPU-native source-first RUN plus GitHub's automatic source archive. The presence of development build targets is not proof of a published runtime package.

## 6. Qualification and limitations

Hosted and firmware readers passed recorded sanitizer and independent formatter media tests in [run 45947512074](https://github.com/Infiltrator-Projects/Filesystem-OMFS/actions/runs/45947512074). The test-only oracle is not a production dependency. Mirror recovery, bitmapless ReplayTV, global ownership reconciliation, formatting, mutation, relocation, signed BOOT and production release qualification remain outstanding; see the migration record.

## 7. Technical references and provenance

- [Technical reference (PDF)](docs/OMFS.pdf) — original-format technical reference as one integrated manual and [PDF stream source](docs/OMFS.pdfstreams); not an operational manual.

- [Pinned central source baseline](https://github.com/Infiltrator-Projects/Filesystems/tree/101026021d9088d80b7f0f472d9061f0e2c688a3/native/filesystems/omfs)
- [Native design](native/filesystems/omfs/DESIGN.md)
- [Migration and qualification plan](MIGRATION_STATUS.md)
- [Earlier compact edition drawing source](docs/OMFS.pdfstreams) and [PDF](docs/OMFS.pdf)
- [Project philosophy](docs/PHILOSOPHY.md)
- [Common ABI](https://github.com/Infiltrator-Projects/Libraries)

Preserve inherited notices and licences on source extraction; new project-authored code uses GPL-3.0-or-later. The [technical reference](docs/OMFS-TECHNICAL-REFERENCE.md) expands original-format research. Production installation and release evidence must be checked separately. Central code or test results are not evidence of an independent provider.
