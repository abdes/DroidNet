// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using DroidNet.Docking.Detail;

namespace DroidNet.Docking.Tests.Detail;

[TestClass]
[TestCategory(nameof(Length))]
[ExcludeFromCodeCoverage]
public class LengthTests
{
    [TestMethod]
    [DataRow("xyz")]
    [DataRow("-1")]
    [DataRow("1e3")]
    [DataRow("300\n")]
    public void Create_WithInvalidString_Throws(string value)
    {
        var act = () => new Width(value);

        _ = act.Should().Throw<ArgumentException>();
    }

    [TestMethod]
    [DataRow("300", "150")]
    [DataRow("12.5", "6.25")]
    [DataRow("3*", "1.5*")]
    [DataRow("*", "0.5*")]
    [DataRow("auto", "auto")]
    [DataRow("", "")]
    [DataRow(null, null)]
    public void Half_DividesPixelsAndSharesAlone(string? value, string? half)
        => _ = new Width(value).Half().Should().Be(half);

    [TestMethod]
    [DataRow("300", true, false, false)]
    [DataRow("2*", false, true, false)]
    [DataRow("auto", false, false, true)]
    [DataRow("", false, false, false)]
    public void Kind_IsOneOfPixelsShareAndAuto(string value, bool isPixels, bool isStar, bool isAuto)
    {
        var length = new Height(value);

        _ = length.IsPixels.Should().Be(isPixels);
        _ = length.IsStar.Should().Be(isStar);
        _ = length.IsAuto.Should().Be(isAuto);
    }
}
