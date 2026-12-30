// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Console.Variables;

/// <summary>The first part of the names of some variables, such as <c>vtx</c>, which is a section of the dialog.</summary>
/// <param name="Id">The part, as it is in the names.</param>
/// <param name="Title">What the section is called.</param>
/// <param name="Guide">When to open the section: the problems its variables help with; empty when nobody has said.</param>
/// <param name="Glyph">The icon of the section.</param>
internal sealed record EngineDomain(string Id, string Title, string Guide, string Glyph)
{
    // The order of the sections. The prefixes are the engine's, which has "nput" for input.
    // A domain that is not here comes after them, under its own name.
    private static readonly EngineDomain[] Known =
    [
        new("vtx", "Renderer", "Shadows, fog or sky look wrong, or frames take too long", "\uE706"),
        new("ngin", "Engine", "The frame rate needs a limit, or script changes don't show up", "\uE950"),
        new("gfx", "Graphics", "The picture tears, or the frame rate is stuck", "\uE7F4"),
        new("cntt", "Content", "A cooked file seems damaged, or too much is loaded", "\uE8B7"),
        new("scripting", "Scripting", "A script runs too long, starts slowly, or misses input", "\uE943"),
        new("phys", "Physics", "Things fall too fast, or too much is simulated", "\uE9F5"),
        new("nput", "Input", "Keys, mouse or gamepad don't do what they should", "\uE765"),
        new("host", "Player", "The game's window shows too much, or too little", "\uE768"),
    ];

    /// <summary>Gets the position of the section: that of its domain, or the one after all that are known.</summary>
    public int Order
    {
        get
        {
            var index = Array.FindIndex(Known, domain => string.Equals(domain.Id, this.Id, StringComparison.Ordinal));
            return index < 0 ? Known.Length : index;
        }
    }

    /// <summary>Gets the domain of a variable.</summary>
    /// <param name="variable">The variable's name.</param>
    /// <returns>The domain.</returns>
    public static EngineDomain Of(string variable)
    {
        var id = variable.Split('.', 2)[0];
        return Array.Find(Known, domain => string.Equals(domain.Id, id, StringComparison.Ordinal)) ?? new(id, id, string.Empty, "\uE9E9");
    }
}
