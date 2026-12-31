// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace Oxygen.Editor.Data.Migrations;

/// <summary>Drops the positions of windows by their URL. A window's position is one of the settings now.</summary>
public partial class DropWindowPlacements : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
        => _ = migrationBuilder.DropTable(name: "WindowPlacements");

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
    {
        _ = migrationBuilder.CreateTable(
            name: "WindowPlacements",
            columns: table => new
            {
                Id = table.Column<int>(type: "INTEGER", nullable: false)
                    .Annotation(name: "Sqlite:Autoincrement", value: true),
                PlacementKey = table.Column<string>(type: "TEXT", maxLength: 255, nullable: false),
                PlacementData = table.Column<string>(type: "TEXT", maxLength: 255, nullable: false),
            },
            constraints: table => table.PrimaryKey(name: "PK_WindowPlacements", columns: x => x.Id));

        _ = migrationBuilder.CreateIndex(
            name: "IX_WindowPlacements_PlacementKey",
            table: "WindowPlacements",
            column: "PlacementKey",
            unique: true);
    }
}
