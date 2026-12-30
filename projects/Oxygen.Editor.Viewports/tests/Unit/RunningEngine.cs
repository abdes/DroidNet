// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Moq;
using Oxygen.Editor.Runtime.Engine;

namespace Oxygen.Editor.Viewports.Unit.Tests;

/// <summary>Creates the engine that a pane under test draws with.</summary>
internal static class RunningEngine
{
    /// <summary>Creates an engine that runs and refuses every call that a test has not set up.</summary>
    /// <returns>The engine.</returns>
    public static Mock<IEngineService> CreateStrict()
    {
        var engine = new Mock<IEngineService>(MockBehavior.Strict);
        _ = engine.SetupGet(static service => service.State).Returns(EngineServiceState.Running);
        return engine;
    }
}
