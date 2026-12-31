// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace Oxygen.Editor.Data.Migrations;

/// <summary>Drops the state of the Content Explorer of each project. Its folders are one of its settings now, and the rest is the user's.</summary>
public partial class DropContentExplorerState : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
        => _ = migrationBuilder.DropColumn(name: "ContentExplorerState", table: "ProjectsUsage");

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
        => _ = migrationBuilder.AddColumn<string>(
            name: "ContentExplorerState",
            table: "ProjectsUsage",
            type: "TEXT",
            maxLength: 2048,
            nullable: false,
            defaultValue: string.Empty);
}
