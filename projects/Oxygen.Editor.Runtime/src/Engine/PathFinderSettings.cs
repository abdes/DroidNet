// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.Engine;

/// <summary>
///     Engine path resolution settings.
/// </summary>
public sealed class PathFinderSettings
{
    /// <summary>
    ///     Gets or sets the root folder of the engine, against which its relative paths are resolved.
    /// </summary>
    public string? EngineRootPath { get; set; }

    /// <summary>
    ///     Gets or sets the shader library path.
    /// </summary>
    public string? ShaderLibraryPath { get; set; }

    /// <summary>
    ///     Gets the source mount folders by mount name. External scripts store mount paths,
    ///     <c>/&lt;Mount&gt;/&lt;path in mount&gt;</c>, resolved through them.
    /// </summary>
    public IDictionary<string, string> SourceMounts { get; } = new Dictionary<string, string>(StringComparer.Ordinal);

    /// <summary>
    ///     Gets or sets the script bytecode cache path.
    /// </summary>
    public string? ScriptBytecodeCachePath { get; set; }
}
