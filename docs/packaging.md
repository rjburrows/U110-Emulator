# Building installers

The [manual workflow](../.github/workflows/package.yml) builds macOS and Windows packages for the selected revision. It has read-only repository permissions and uploads artifacts without publishing a release.

## Version policy

Keep the application version during ordinary development. Reconfigure CMake after changing commits and check the revision in **Tools → Copy diagnostics**. A dirty marker means the local tree has changes.

For a public binary change, use the next unused U-110 patch number independently of the other instruments. Match CMake, app and plug-in metadata, installers, guides, release title and tag. Never overwrite, move or delete published tags. Reserve a suffix such as `-r2` for an exceptional packaging correction with byte-identical, previously distributed binaries. The ordinary installer builder rejects reused versions, including those found only in revision tags.

Fetch current tags before packaging with `git fetch --tags` and use `git fetch --unshallow` for a shallow checkout. The workflow fetches full history and tags. The check uses the local tag list. For historical verification use the original archives, the offline tests or `--format zip` in a clean checkout. Never publish a historical dry run.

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

Once the workflow is on the default branch, select **Actions → Build installers → Run workflow** on the untagged release commit’s branch. Record the run URL and confirm its commit matches the local candidate.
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
DAW recall on clean machines. The workflow has no Developer ID, notarization or
Authenticode credentials. Compilation alone does not establish host support.
See [validation status](release-readiness.md).

## Checks before packaging

The workflow requires historical recall, stable plug-in identity, the remaining public tests and [pluginval](https://github.com/Tracktion/pluginval/blob/develop/docs/Command%20line%20options.md) VST3 validation at level 5 with GUI tests excluded. macOS also registers a copy of the candidate AU on the disposable runner for auval. Verify the local ROM-dependent [performance and playback checks](processor-performance.md#private-release-checks) separately.

The workflow compares the final ZIP manifest and revision with the build. It expands the macOS package and checks the component payloads, fixed destinations, receipt IDs, bundle versions, non-relocation and upgrade flags. On the disposable Windows runner it installs the full package to a temporary app folder and the standard VST3 folder, then compares the installed files with the ZIP. These jobs do not publish a release.

Actions use full commit references. Review weekly Dependabot proposals against upstream tags and their release notes. The JUCE checkout and the two platform-specific pluginval archive hashes are separate manual pins. Review these when upgrading and verify both architectures and Windows before accepting new baselines.
