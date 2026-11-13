// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Projects;

/// <summary>
/// The identity a project's pak keeps across its builds: a pak's source key outlives its versions, so the project keeps
/// the one its first build created, with the content version of its last build.
/// </summary>
/// <param name="SourceKey">The pak's source key, a UUIDv7.</param>
/// <param name="ContentVersion">The content version of the last build.</param>
public sealed record PakIdentity(Guid SourceKey, ushort ContentVersion);
