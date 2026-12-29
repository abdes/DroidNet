//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

#include <Oxygen/Clap/Command.h>
#include <Oxygen/Clap/Fluent/CommandBuilder.h>
#include <Oxygen/Clap/Fluent/DSL.h>
#include <Oxygen/Clap/Option.h>
#include <Oxygen/Cooker/Tools/PakTool/CliBuilder.h>
#include <Oxygen/Cooker/Tools/PakTool/PakToolOptions.h>
#include <Oxygen/Data/CookedSource.h>

namespace oxygen::content::pak::tool {

namespace {

  using oxygen::clap::Command;
  using oxygen::clap::CommandBuilder;
  using oxygen::clap::Option;
  using oxygen::clap::Options;

  constexpr auto kBuildDetails = R"(
Packs all the assets of the sources, and the data that these assets use, into
one pak. Data that no asset uses is left out.

All content must lie under one mount, the first part of its virtual paths, such
as /Game. What it references in another mount is not copied: name the pak that
holds it with --dependency-pak.

The same sources and options always give the same bytes.)";

  constexpr auto kBuildExamples = R"(
Pack a game that uses the engine's content:

  Oxygen.Cooker.PakTool build --loose-source .cooked/Game
    --dependency-pak engine.pak --out release/game.pak
    --catalog-out release/game.catalog.json --content-version 1
    --source-key 018f8f8f-1234-7abc-8def-0123456789ab

Merge a game and its patch into one new pak:

  Oxygen.Cooker.PakTool build --pak-source release/game.pak
    --pak-source release/patch-1.pak --dependency-pak engine.pak
    --out next/game.pak --catalog-out next/game.catalog.json
    --content-version 3 --source-key 018f8f8f-1234-7abc-8def-0123456789ad)";

  constexpr auto kPatchDetails = R"(
Compares the sources with the base paks, and packs only the difference.

The sources are all the content as it must be after the patch, not only what
changed. An asset that is new or changed goes into the patch. One that did not
change stays in the bases. One that the sources no longer hold is deleted:
without any source, the patch deletes everything.

The patch works only directly above the exact base paks it was built against, in
the same order.)";

  constexpr auto kPatchExamples = R"(
Patch a released game:

  Oxygen.Cooker.PakTool patch --loose-source .cooked/Game
    --base-pak release/game.pak --dependency-pak engine.pak
    --out release/patch-1.pak --catalog-out release/patch-1.catalog.json
    --manifest-out release/patch-1.manifest.json --content-version 2
    --source-key 018f8f8f-1234-7abc-8def-0123456789ac

For a second patch on top of the first one, give both paks as bases:

    --base-pak release/game.pak --base-pak release/patch-1.pak)";

  constexpr auto kFiles = R"(
The pak, its catalog and its manifest are published together, once all of them
are complete. When the build fails, the files of the earlier run stay as they
were. The JSON files are for people and other programs: the engine and later
patches read the catalog inside the pak.)";

  constexpr auto kExitCodes = R"(
  0  The files were built and published.
  1  The command line was refused.
  2  An input, an output path, a mount or a script cannot be used.
  3  The build failed. The errors say why, and nothing was published.
  4  A file could not be published, or the tool itself failed.)";

  //! The text of a raw string literal, which starts on the line after it.
  constexpr auto Text(std::string_view literal) -> std::string
  {
    literal.remove_prefix(1);
    return std::string(literal);
  }

  auto BuildToolOptions(PakToolOutputOptions& options)
    -> std::shared_ptr<Options>
  {
    auto group = std::make_shared<Options>("Tool Options");

    group->Add(Option::WithKey("quiet")
        .About("Print only warnings and errors")
        .Short("q")
        .Long("quiet")
        .WithValue<bool>()
        .DefaultValue(false, "false")
        .ImplicitValue(true, "true")
        .StoreTo(&options.quiet)
        .Build());

    group->Add(Option::WithKey("no-color")
        .About("Print without colors")
        .Long("no-color")
        .WithValue<bool>()
        .DefaultValue(false, "false")
        .ImplicitValue(true, "true")
        .StoreTo(&options.no_color)
        .Build());

    group->Add(Option::WithKey("diagnostics-file")
        .About(
          "Write a JSON report of the run to this file, also when the build "
          "fails. A run that ends with exit code 2 before any script is "
          "sealed writes none")
        .Long("diagnostics-file")
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("PATH")
        .StoreTo(&options.diagnostics_file)
        .Build());

    return group;
  }

  auto BuildRequestOptions(PakToolRequestOptions& options)
    -> std::shared_ptr<Options>
  {
    auto group = std::make_shared<Options>("Request Options");

    group->Add(Option::WithKey("loose-source")
        .About("A loose cooked root to pack: the folder with the file "
               "container.index.bin. Repeat it for several; when two sources "
               "hold the same asset, the later one wins")
        .Long("loose-source")
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("DIR")
        .Repeatable()
        .CallOnEachValue([&options](const std::filesystem::path& path) -> void {
          options.sources.push_back(data::CookedSource {
            .kind = data::CookedSourceKind::kLooseCooked,
            .path = path,
          });
        })
        .Build());

    group->Add(Option::WithKey("mount")
        .About("The folder of a source mount, to find the scripts whose source "
               "is still a file outside the cooked content. Repeat it for "
               "several mounts")
        .Long("mount")
        .WithValue<std::string>()
        .UserFriendlyName("NAME=DIR")
        .Repeatable()
        .CallOnEachValue([&options](const std::string& mount) -> void {
          options.source_mounts.push_back(mount);
        })
        .Build());

    group->Add(Option::WithKey("mounts")
        .About("A mounts file that overrides every .mounts.json; used like "
               "--mount")
        .Long("mounts")
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("FILE")
        .StoreTo(&options.mounts_file)
        .Build());

    group->Add(Option::WithKey("root")
        .About("The project whose .mounts.json names the source mounts. "
               "Default: the working directory, when --mount or --mounts "
               "is given")
        .Long("root")
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("DIR")
        .StoreTo(&options.project_root)
        .Build());

    group->Add(Option::WithKey("dependency-pak")
        .About("A pak of another mount whose content this pak references, such "
               "as engine.pak. Nothing of it is copied. Repeat it for several, "
               "the lowest layer first")
        .Long("dependency-pak")
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("PATH")
        .Repeatable()
        .CallOnEachValue([&options](const std::filesystem::path& path) -> void {
          options.dependency_paks.push_back(path);
        })
        .Build());

    group->Add(Option::WithKey("pak-source")
        .About(
          "A pak to pack again. Repeat it for several. It shares one order "
          "with --loose-source, and a patch must follow its bases")
        .Long("pak-source")
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("PATH")
        .Repeatable()
        .CallOnEachValue([&options](const std::filesystem::path& path) -> void {
          options.sources.push_back(data::CookedSource {
            .kind = data::CookedSourceKind::kPak,
            .path = path,
          });
        })
        .Build());

    group->Add(Option::WithKey("out")
        .About("The pak to write. Missing folders are created")
        .Long("out")
        .Required()
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("PATH")
        .StoreTo(&options.output_pak)
        .Build());

    group->Add(Option::WithKey("catalog-out")
        .About("The JSON copy of the pak's catalog to write, for tools that "
               "inspect a release without opening the pak")
        .Long("catalog-out")
        .Required()
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("PATH")
        .StoreTo(&options.catalog_output)
        .Build());

    group->Add(Option::WithKey("content-version")
        .About(
          "Your version of the content, from 0 to 65535. A patch fits only "
          "the version of the base that it was built against")
        .Long("content-version")
        .Required()
        .WithValue<uint16_t>()
        .UserFriendlyName("U16")
        .StoreTo(&options.content_version)
        .Build());

    group->Add(Option::WithKey("source-key")
        .About(
          "The identity of this pak: a UUID version 7 in lowercase. No two "
          "mounted paks share one, so a patch needs its own")
        .Long("source-key")
        .Required()
        .WithValue<std::string>()
        .UserFriendlyName("UUIDV7")
        .StoreTo(&options.source_key)
        .Build());

    group->Add(Option::WithKey("no-crc32")
        .About("Store no checksum in the pak, which can then not be verified")
        .Long("no-crc32")
        .WithValue<bool>()
        .DefaultValue(true, "true")
        .ImplicitValue(false, "false")
        .StoreTo(&options.compute_crc32)
        .Build());

    group->Add(Option::WithKey("fail-on-warnings")
        .About("Fail the build when it gives a warning")
        .Long("fail-on-warnings")
        .WithValue<bool>()
        .DefaultValue(false, "false")
        .ImplicitValue(true, "true")
        .StoreTo(&options.fail_on_warnings)
        .Build());

    return group;
  }

  auto BuildFullBuildOptions(PakToolBuildCommandOptions& options)
    -> std::shared_ptr<Options>
  {
    auto group = std::make_shared<Options>("Build Options");

    group->Add(Option::WithKey("manifest-out")
        .About(
          "Also write a manifest: a JSON list of the assets of the pak and "
          "of what it requires from other mounts")
        .Long("manifest-out")
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("PATH")
        .StoreTo(&options.manifest_output)
        .Build());

    return group;
  }

  auto BuildPatchOptions(PakToolPatchCommandOptions& options)
    -> std::shared_ptr<Options>
  {
    auto group = std::make_shared<Options>("Patch Options");

    group->Add(Option::WithKey("base-pak")
        .About("A pak that the patch will be mounted on. Repeat it for all of "
               "them, the lowest layer first: the game, then its earlier "
               "patches")
        .Long("base-pak")
        .Required()
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("PATH")
        .Repeatable()
        .CallOnEachValue([&options](const std::filesystem::path& path) -> void {
          options.base_paks.push_back(path);
        })
        .Build());

    group->Add(Option::WithKey("manifest-out")
        .About("The manifest to write: a JSON list of what the patch creates, "
               "replaces, deletes and requires")
        .Long("manifest-out")
        .Required()
        .WithValue<std::filesystem::path>()
        .UserFriendlyName("PATH")
        .StoreTo(&options.manifest_output)
        .Build());

    return group;
  }

} // namespace

auto BuildBuildCommand(PakToolCliOptions& options) -> std::shared_ptr<Command>
{
  return CommandBuilder("build")
    .About("Build a complete pak from cooked content.")
    .Details(Text(kBuildDetails))
    .WithSection("FILES", Text(kFiles))
    .WithSection("EXIT CODES", Text(kExitCodes))
    .WithSection("EXAMPLES", Text(kBuildExamples))
    .WithOptions(BuildToolOptions(options.output))
    .WithOptions(BuildRequestOptions(options.request))
    .WithOptions(BuildFullBuildOptions(options.build))
    .Build();
}

auto BuildPatchCommand(PakToolCliOptions& options) -> std::shared_ptr<Command>
{
  return CommandBuilder("patch")
    .About("Build a pak with what changed since earlier paks.")
    .Details(Text(kPatchDetails))
    .WithSection("FILES", Text(kFiles))
    .WithSection("EXIT CODES", Text(kExitCodes))
    .WithSection("EXAMPLES", Text(kPatchExamples))
    .WithOptions(BuildToolOptions(options.output))
    .WithOptions(BuildRequestOptions(options.request))
    .WithOptions(BuildPatchOptions(options.patch))
    .Build();
}

} // namespace oxygen::content::pak::tool
