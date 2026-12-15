# Local release preparation

The intended public repository name is **rjburrows/U110-Emulator**. This document
does not create a remote. The workflow is manual only and has read-only repository
permissions. It does not publish a release, push commits or install software.

## Build inputs

Use a clean checkout of the exact release commit and the [pinned JUCE source](../README.md#build-and-test).
Use Python 3.12, CMake 3.22 or newer and a fresh build directory. Enable
`U110_BUILD_PLUGIN` and leave local copying off. Use the default JUCE output
locations. On macOS use a build directory outside synced documents,
for example one made with `mktemp -d /private/tmp/u110-build.XXXXXX`.
Finder metadata added during sync can prevent code signing even after a clean build.
The [workflow](../.github/workflows/package.yml) records the full commands.

- macOS uses arm64 and x86_64 together with deployment target 11.0. The packaging
  script checks each bundle version, slices, system dependencies and signature.
  The system installer offers Standalone, AU and VST3. Documentation goes to
  `/Library/Application Support/U110Emulator`.
- Windows uses Visual Studio 2022 x64, static runtime, Git for Windows patch and
  Inno Setup 6.3 or newer. The installer offers Standalone and VST3. Preserve the
  whole VST3 directory. The default destination is the shared 64-bit VST3 folder.

Run CTest first. The ordinary build never invokes installer compilers. After
approval, a maintainer can dispatch **Build installers** on the intended commit.
The explicit CMake target is `u110_package`. It refuses overwriting prior packages.
Keep dependency checkouts and private media outside tracked source.

## Windows validation through GitHub Actions

After publication is authorised and the workflow is on the default branch,
select **Actions → Build installers → Run workflow** on the release branch or
tag. Record the run URL and confirm its commit matches the local candidate.
One dispatch builds both Windows x64 and universal macOS. No local Windows
installer build is needed.

1. Check the Windows job for a passing Release CTest run before packaging.
2. Wait for **Collect both platforms** to verify the downloads. A Windows
   artifact alone does not establish that collection succeeded.
3. Extract the Windows files into an empty directory. In PowerShell, run
   `Get-FileHash .\*-Setup.exe, .\*-Windows-x64.zip -Algorithm SHA256`
   and compare both values with the Windows SHA-256 manifest.
4. On a clean Windows x64 system, test standalone launch and VST3 discovery,
   playback and project recall. Test upgrade and uninstall. Record the Windows
   and host versions and results alongside the run URL.

## Review before distribution

Each platform produces a manual ZIP, an installer and a SHA-256 manifest.
Names begin with U110Emulator and the CMake version. The suffixes are
`macOS-universal.pkg`, `macOS-universal.zip`, `Windows-x64-Setup.exe` and
`Windows-x64.zip`. The two platform artifacts expire after seven days.
The collection job verifies all four downloads before retaining
`U110Emulator-installers` for fourteen days.

Inspect the source snapshot, notices and Build-info.json. Verify hashes again
after downloading. Check installation, upgrade, removal, duplicate plug-ins and
DAW recall on clean machines. The workflow has no Developer ID, notarisation or
Authenticode credentials. Compilation alone does not establish host support.
See [validation status](release-readiness.md).
