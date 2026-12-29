// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.IO.Abstractions;
using AwesomeAssertions;
using DryIoc;
using DryIoc.Microsoft.DependencyInjection;
using Oxygen.Editor.ProjectExplorer.Templates;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.ProjectExplorer.Tests;

[TestClass]
[TestCategory(nameof(ProjectExplorerModule))]
public class ProjectExplorerModuleTests
{
    [TestMethod]
    public void Register_TemplatesOfALocalFolder_CanBeLoaded()
    {
        using var container = new Container(DryIocAdapter.MicrosoftDependencyInjectionRules);
        container.RegisterInstance<IFileSystem>(new MockFileSystem());

        new ProjectExplorerModule().Register(container);

        _ = container.Resolve<ITemplatesSource>().CanLoad(new Uri("file:///C:/Templates/Template.json")).Should().BeTrue();
    }
}
