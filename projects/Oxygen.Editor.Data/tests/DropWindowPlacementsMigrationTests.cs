// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using Microsoft.Data.Sqlite;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Infrastructure;
using Microsoft.EntityFrameworkCore.Migrations;
using Oxygen.Editor.Data.Models;

namespace Oxygen.Editor.Data.Tests;

/// <summary>A database from before the positions of windows were settings loses their table, and nothing else.</summary>
[TestClass]
[ExcludeFromCodeCoverage]
public sealed class DropWindowPlacementsMigrationTests
{
    private const string Before = "20241124075532_InitialCreate";

    /// <summary>The other tables and their records stay.</summary>
    [TestMethod]
    public void Migrate_OlderDatabase_DropsOnlyTheTableOfPositions()
    {
        using var connection = new SqliteConnection("Data Source=:memory:");
        connection.Open();
        using var state = new PersistentState(new DbContextOptionsBuilder<PersistentState>().UseSqlite(connection).Options);
        var migrator = state.GetService<IMigrator>();
        migrator.Migrate(Before);
        var tables = ReadTables(connection);
        _ = state.Settings.Add(new ModuleSetting { SettingsModule = "Shell", Name = "Kept", JsonValue = "1" });
        _ = state.SaveChanges();

        migrator.Migrate();

        _ = tables.Should().Contain("WindowPlacements");
        _ = ReadTables(connection).Should().BeEquivalentTo(tables.Except(["WindowPlacements"], StringComparer.Ordinal));
        _ = state.Settings.Count().Should().Be(1);
    }

    /// <summary>The editor of before can use the database again after the way back.</summary>
    [TestMethod]
    public void Migrate_BackAgain_HasTheTableOfPositions()
    {
        using var connection = new SqliteConnection("Data Source=:memory:");
        connection.Open();
        using var state = new PersistentState(new DbContextOptionsBuilder<PersistentState>().UseSqlite(connection).Options);
        var migrator = state.GetService<IMigrator>();
        migrator.Migrate();

        migrator.Migrate(Before);

        _ = ReadTables(connection).Should().Contain("WindowPlacements");
    }

    private static List<string> ReadTables(SqliteConnection connection)
    {
        using var command = connection.CreateCommand();
        command.CommandText = "SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite_%' AND name NOT LIKE '__EF%'";
        using var reader = command.ExecuteReader();
        List<string> tables = [];
        while (reader.Read())
        {
            tables.Add(reader.GetString(0));
        }

        return tables;
    }
}
