// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using CommunityToolkit.WinUI;
using DroidNet.Tests;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.Controls;
using Oxygen.Editor.SceneInspector.Components.Cameras;
using Oxygen.Editor.SceneInspector.Components.Fog;
using Oxygen.Editor.SceneInspector.Components.Lights;
using Oxygen.Editor.World;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.SceneInspector.Unit.UI.Tests;

/// <summary>Every number of a component shows the unit that the property schema declares for UIs, or none.</summary>
[TestClass]
internal sealed class ComponentUnitsTests : VisualUserInterfaceTests
{
    // The fields whose tag is not the name of the one property they show.
    private static readonly Dictionary<string, PropertyUnit> OtherFields = new(StringComparer.Ordinal)
    {
        ["FieldOfView"] = SceneSchema.PerspectiveCamera.DisplayUnits.FieldOfViewDegrees,
        ["CascadeDistance4"] = SceneSchema.DirectionalLight.DisplayUnits.CascadeDistance3,
        ["SunAzimuth"] = SceneSchema.Transform.DisplayUnits.Rotation,
        ["SunElevation"] = SceneSchema.Transform.DisplayUnits.Rotation,
    };

    [TestMethod]
    [DataRow(typeof(PerspectiveCameraView), typeof(SceneSchema.PerspectiveCamera))]
    [DataRow(typeof(OrthographicCameraView), typeof(SceneSchema.OrthographicCamera))]
    [DataRow(typeof(DirectionalLightView), typeof(SceneSchema.DirectionalLight))]
    [DataRow(typeof(DirectionalLightShadowsView), typeof(SceneSchema.DirectionalLight))]
    [DataRow(typeof(LocalLightPropertiesView), typeof(SceneSchema.PointLight))]
    [DataRow(typeof(SpotLightView), typeof(SceneSchema.SpotLight))]
    [DataRow(typeof(LocalFogVolumeView), typeof(SceneSchema.LocalFogVolume))]
    public Task EachFieldShowsTheUnitOfItsProperty(Type view, Type component) => EnqueueAsync(async () =>
    {
        var content = (UserControl)Activator.CreateInstance(view)!;
        await LoadTestContentAsync(new ScrollViewer { Width = 400, Content = content }).ConfigureAwait(true);
        foreach (var section in content.FindDescendants().OfType<PropertiesExpander>())
        {
            section.IsExpanded = true;
        }

        content.UpdateLayout();

        var units = component.GetNestedType("DisplayUnits")!;
        var fields = content.FindDescendants().OfType<NumberField>().Select(static field => (Tag: (string)field.Tag, field.PropertyUnit)).ToArray();
        _ = fields.Should().NotBeEmpty();
        _ = fields.Should().BeEquivalentTo(fields.Select(field => (field.Tag, OtherFields.GetValueOrDefault(field.Tag) ?? units.GetProperty(field.Tag)?.GetValue(obj: null) as PropertyUnit)));
    });
}
