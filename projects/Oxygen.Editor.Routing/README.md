# Oxygen.Editor.Routing

Local (embedded) routed navigation for the Oxygen Editor.

This project adapts the shared `DroidNet.Routing` router to work as a **child
router** hosted inside an existing editor view model tree (rather than as a
top-level, window-targeted router).

In other words:

- **Global/WinUI routing** typically selects a navigation _target_ (often a
  `Window`) and loads the root route into that target.
- **Local editor routing** always routes **inside the currently active target**
  and loads content into **outlets owned by view models**.

## What this module provides

- `LocalRouterContext` / `ILocalRouterContext`
  - A navigation context specialized for child routing.
  - Designed so that local routing is always scoped to `Target.Self` (this is
    the point of “local”).
- `LocalRouteActivator`
  - Loads activated route view models into the correct `IOutletContainer`.
  - Uses the nearest parent route view model that implements `IOutletContainer`,
    or falls back to the context’s `RootViewModel`.
- `LocalRouterContextProvider`
  - A context provider for local routers.
  - Always returns the same local context and treats it as “created” once
    `LocalRouter` is assigned.
- `RouterScopeModule`
  - The `DroidNet.Composition` module that gives a window or panel scope its own
    local router and view location (`IViewLocator`, `ViewModelToView`).
  - Declares the services it shadows: the router and view location over the
    application root, and the local router context over an enclosing routed
    scope (a panel inside a window). It binds the scope's
    `LocalRouterContext.LocalRouter` to the scope's router when the scope opens.

## How local route activation works

The shared router activation pipeline is split into two responsibilities:

1. **Create / reuse view models + run `IRoutingAware` hooks**
   - Done by the shared router’s activation observer (resolved via DI).
2. **Load the resulting view model into the UI tree**
   - Done by the route activator implementation.

This module implements (2) for the editor’s local routing scenario.

Activation behavior in `LocalRouteActivator`:

- If a route has no view model, activation is a no-op.
- Otherwise the activator finds the effective parent container:
  - Walk up to the nearest parent route whose `ViewModel` is non-null.
  - If none exists, use `ILocalRouterContext.RootViewModel`.
- The effective parent must implement `DroidNet.Routing.WinUI.IOutletContainer`.
  - The activator calls `LoadContent(route.ViewModel, route.Outlet)`.
  - If no suitable `IOutletContainer` exists, activation throws.

## How local navigation contexts work

Local routing intentionally does **not** model multi-window / multi-target
navigation:

- `LocalRouterContext` uses `Target.Self` as its `NavigationTargetKey`.
- `LocalRouterContextProvider` ignores the requested target and always returns
  the same context.
- `ActivateContext(...)` is a no-op because the local router does not “activate
  a target” (there is no window/tab to foreground).

If you need to navigate to a different target (e.g., open/activate a different
window), use the parent/global router.

## Using it (scopes)

A local router lives in its own `DroidNet.Composition` scope. Create the scope
with `RouterScopeModule`, then use the local router.

```csharp
using DroidNet.Composition;
using Oxygen.Editor.Routing;

var localContext = new LocalRouterContext(target: navigationTarget)
{
    // Must implement IOutletContainer.
    RootViewModel = rootViewModel,

    // Lets local view models navigate globally when needed.
    ParentRouter = globalRouter,
};

var scope = scopes.Create<IWindowLayer>(
    parent,
    [new RouterScopeModule(localRoutes, localContext), .. windowModules]);

await localContext.LocalRouter.NavigateAsync("/some/local/path");
```

Notes:

- The scope binds `localContext.LocalRouter` to its router when it opens.
- Your host/root view model (and any parent route view models that host
  children) must implement `IOutletContainer` so that routes can load content
  into outlets.

## Relationship to Routing.WinUI

This module reuses WinUI routing primitives (notably `IOutletContainer`) for
outlet-based content loading, but it is **not** a window context provider.

- `Routing.WinUI` (`WindowContextProvider` / `WindowRouteActivator`) is oriented
  around Windows (`Window`) as navigation targets.
- `Oxygen.Editor.Routing` (`LocalRouterContextProvider` / `LocalRouteActivator`)
  is oriented around an already-active editor view model tree as the host.

## Build & test

```powershell
./tooling/Build.ps1 -Solution projects/Oxygen.Editor.Routing/src/Oxygen.Editor.Routing.csproj

traverse Invoke-Tests --start projects/Oxygen.Editor.Routing/tests
```
