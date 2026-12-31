// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace Oxygen.Editor.Data.Migrations;

/// <summary>Drops the last scene of each project. Its open documents are one of its settings now.</summary>
public partial class DropLastOpenedScene : Migration
{
    /// <inheritdoc />
    protected override void Up(MigrationBuilder migrationBuilder)
        => _ = migrationBuilder.DropColumn(name: "LastOpenedScene", table: "ProjectsUsage");

    /// <inheritdoc />
    protected override void Down(MigrationBuilder migrationBuilder)
        => _ = migrationBuilder.AddColumn<string>(
            name: "LastOpenedScene",
            table: "ProjectsUsage",
            type: "TEXT",
            maxLength: 255,
            nullable: false,
            defaultValue: string.Empty);
}
