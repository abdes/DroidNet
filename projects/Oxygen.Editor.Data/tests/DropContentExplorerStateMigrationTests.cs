// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using Microsoft.Data.Sqlite;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Infrastructure;
using Microsoft.EntityFrameworkCore.Migrations;

namespace Oxygen.Editor.Data.Tests;

/// <summary>A database from before the panels kept their own state loses that of the Content Explorer, and nothing else.</summary>
[TestClass]
[ExcludeFromCodeCoverage]
public sealed class DropContentExplorerStateMigrationTests
{
    private const string Before = "20261231200000_DropLastOpenedScene";

    /// <summary>The recent projects stay, with what they have beside it.</summary>
    [TestMethod]
    public void Migrate_OlderDatabase_KeepsTheProjectWithoutItsExplorerState()
    {
        using var connection = new SqliteConnection("Data Source=:memory:");
        connection.Open();
        using var state = new PersistentState(new DbContextOptionsBuilder<PersistentState>().UseSqlite(connection).Options);
        var migrator = state.GetService<IMigrator>();
        migrator.Migrate(Before);
        using (var command = connection.CreateCommand())
        {
            command.CommandText = "INSERT INTO ProjectsUsage (Name, Location, TimesOpened, LastUsedOn, ContentExplorerState) "
                + "VALUES ('Island', 'C:/Island', 3, '2026-12-31 10:00:00', '/Content')";
            _ = command.ExecuteNonQuery();
        }

        migrator.Migrate();

        var project = state.ProjectUsageRecords.Single();
        _ = (project.Name, project.Location, project.TimesOpened).Should().Be(("Island", "C:/Island", 3));
        _ = HasExplorerState(connection).Should().BeFalse();
    }

    /// <summary>The editor of before can use the database again after the way back.</summary>
    [TestMethod]
    public void Migrate_BackAgain_HasTheColumnOfTheExplorer()
    {
        using var connection = new SqliteConnection("Data Source=:memory:");
        connection.Open();
        using var state = new PersistentState(new DbContextOptionsBuilder<PersistentState>().UseSqlite(connection).Options);
        var migrator = state.GetService<IMigrator>();
        migrator.Migrate();

        migrator.Migrate(Before);

        _ = HasExplorerState(connection).Should().BeTrue();
    }

    private static bool HasExplorerState(SqliteConnection connection)
    {
        using var command = connection.CreateCommand();
        command.CommandText = "SELECT COUNT(*) FROM pragma_table_info('ProjectsUsage') WHERE name = 'ContentExplorerState'";
        return (long)command.ExecuteScalar()! == 1;
    }
}
