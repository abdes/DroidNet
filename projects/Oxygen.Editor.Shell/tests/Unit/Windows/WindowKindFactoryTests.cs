// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using DroidNet.Aura;
using DroidNet.Aura.Decoration;
using DroidNet.Aura.Settings;
using DroidNet.Aura.Windowing;
using DroidNet.Config;
using DroidNet.Routing;
using Moq;
using Oxygen.Editor.Shell.Menus;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Shell.Unit.Tests.Windows;

/// <summary>Every window that the router opens is made from its kind.</summary>
[TestClass]
public sealed class WindowKindFactoryTests
{
    private static readonly WindowDecorationOptions Style = WindowDecorationBuilder.ForMainWindow().WithMenu(MainMenuProvider.Id).Build();
    private static readonly WindowKind Styled = new("styled", new WindowCategory("one"), "/one") { Style = Style };
    private static readonly WindowKind Plain = new("plain", new WindowCategory("two"), "/two");

    private readonly Mock<IWindowFactory> windows = new();
    private readonly Mock<IWindowDecorationSettings> styles = new();

    /// <summary>The style of a kind, with its menu, is the one of its category. A kind without one leaves that to Aura.</summary>
    [TestMethod]
    public void Create_GivesAuraTheStyleOfEachKindThatHasOne()
    {
        _ = this.CreateFactory();

        this.styles.Verify(value => value.SetApplicationDefault(Styled.Category, Style), Times.Once());
        this.styles.VerifyNoOtherCalls();
    }

    /// <summary>A navigation to a kind gets a window of its category, and each one a window of its own.</summary>
    [TestMethod]
    public void GetWindow_OfAKind_CreatesOneOfItsCategoryEachTime()
    {
        _ = this.windows.Setup(static value => value.CreateDecoratedWindow<RoutedWindow>(It.IsAny<WindowCategory>())).Returns(Task.FromResult<RoutedWindow>(null!));
        var factory = this.CreateFactory();

        _ = factory.GetWindow(Plain.CreateNavigation().Target!);
        _ = factory.GetWindow(Plain.CreateNavigation().Target!);

        this.windows.Verify(static value => value.CreateDecoratedWindow<RoutedWindow>(Plain.Category), Times.Exactly(2));
        this.windows.VerifyNoOtherCalls();
    }

    /// <summary>A target that is no kind is a mistake of whoever navigates.</summary>
    [TestMethod]
    public void GetWindow_OfAnUnknownKind_IsRefused()
    {
        var factory = this.CreateFactory();

        var get = () => factory.GetWindow(new Target { Name = "unknown" });

        _ = get.Should().Throw<ArgumentException>();
        this.windows.VerifyNoOtherCalls();
    }

    private WindowKindFactory CreateFactory()
        => new(new Lazy<IWindowFactory>(this.windows.Object), Mock.Of<ISettingsService<IWindowDecorationSettings>>(service => service.Settings == this.styles.Object), [Styled, Plain]);
}
