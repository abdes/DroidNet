// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura.Decoration;
using DroidNet.Aura.Theming;
using DroidNet.Aura.Windowing;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Data;

namespace DroidNet.Routing.Debugger;

/// <summary>
///     Provides application-specific behavior to supplement the default Application
/// class.
/// </summary>
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "App must be public")]
public partial class App
{
    private readonly IRouter router;
    private readonly IValueConverter vmToViewConverter;
    private readonly IHostApplicationLifetime lifetime;

    /// <summary>
    ///     Initializes a new instance of the <see cref="App" /> class.
    ///     <para>
    ///     In this project architecture, the single instance of the application is created by the
    ///     User Interface hosted service as part of the application host initialization. Its
    ///     lifecycle is managed together with the rest of the services.
    ///     </para>
    /// </summary>
    /// <param name="lifetime">
    ///     The host application lifetime, used to imperatively exit the application when needed.
    /// </param>
    /// <param name="router">The application router.</param>
    /// <param name="converter">
    ///     The ViewModel-to-View converter. Will be added as an App resource, to make it available
    ///     to XAML.
    /// </param>
    /// <param name="windowManager">
    ///     Window manager service - injected to force early initialization before navigation.
    /// </param>
    /// <param name="backdropService">Paints the background of every window.</param>
    /// <param name="chromeService">Decorates every window.</param>
    /// <param name="themeModeService">Gives every window the theme of the settings.</param>
    /// <remarks>
    ///     The <paramref name="converter" /> needs to be available in the XAML as a static
    ///     resource. However, because it has dependencies injected via the Dependency Injector, we
    ///     create it in the code behind and programmatically add it as a static resource after the
    ///     application is <see cref="OnLaunched">launched</see>.
    /// </remarks>
    public App(
        IHostApplicationLifetime lifetime,
        IRouter router,
        [FromKeyedServices("VmToView")]
        IValueConverter converter,
        IWindowManagerService windowManager,
        WindowBackdropService backdropService,
        WindowChromeService chromeService,
        IAppThemeModeService themeModeService)
    {
        // They follow the windows and the settings as soon as they exist. Without them the windows of floating panels have no
        // background of their own.
        _ = windowManager;
        _ = backdropService;
        _ = chromeService;
        _ = themeModeService;

        this.lifetime = lifetime;
        this.router = router;
        this.vmToViewConverter = converter;
        this.InitializeComponent();
    }

    /// <summary>
    /// Invoked when the application is launched.
    /// </summary>
    /// <param name="args">Details about the launch request and process.</param>
    protected override async void OnLaunched(LaunchActivatedEventArgs args)
    {
        Current.Resources["VmToViewConverter"] = this.vmToViewConverter;

        try
        {
            await this.router.NavigateAsync(
                "/workspace(dock:(app:Welcome//routes:Config;bottom=url-tree//url-tree:Parser;left;w=300//router-state:Recognizer;right;w=400))",
                new FullNavigation() { Target = Target.Main }).ConfigureAwait(true);
        }
        catch (NavigationFailedException)
        {
            this.lifetime.StopApplication();
        }

        // "/(dock:(app:Welcome//routes:Config/Routes;left//url-tree:Parser/UrlTree;bottom=routes//routes-top:Config/Routes;top//router-state:Router/State;right//routes-bottom:Config/Routes;minimized;bottom//router-state-m:Router/State;minimized;with=router-state//routes-top-m:Config/Routes;minimized;top))",

        // "/(app:Welcome//dock:(1:One;lef;pinned//2:Two;below=1//3:Three;left;pinned//4:Four;bottom))",

        // "/(app:Blank//dock:left(routes:Config/Routes;pinned))",
        // "/(app:Home/Welcome//dock:left(1:One;pinned//2:Two;below=1//3:Three;pinned;above=2//4:Four))",
        // "/DockTest",
    }
}
