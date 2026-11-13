// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ContentPipeline.TestSupport;

/// <summary>Names the tools of a test: the import tool it runs, and the pak tool when the test packs.</summary>
/// <param name="toolPath">The import tool.</param>
/// <param name="pakToolPath">The pak tool, or none for a test that never packs.</param>
internal sealed class FixedToolLocator(string toolPath, string? pakToolPath = null) : IEngineContentPipelineToolLocator
{
    public string GetImportToolPath() => toolPath;

    public string GetPakToolPath() => pakToolPath ?? throw new FileNotFoundException("This test names no pak tool.");
}
