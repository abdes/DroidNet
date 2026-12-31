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

/// <summary>A database from before the open documents were kept loses the last scene of each project, and nothing else.</summary>
[TestClass]
[ExcludeFromCodeCoverage]
public sealed class DropLastOpenedSceneMigrationTests
{
    private const string Before = "20261231120000_DropWindowPlacements";

    /// <summary>The recent projects stay, with what they have beside the scene.</summary>
    [TestMethod]
    public void Migrate_OlderDatabase_KeepsTheProjectWithoutItsLastScene()
    {
        using var connection = new SqliteConnection("Data Source=:memory:");
        connection.Open();
        using var state = new PersistentState(new DbContextOptionsBuilder<PersistentState>().UseSqlite(connection).Options);
        var migrator = state.GetService<IMigrator>();
        migrator.Migrate(Before);
        using (var command = connection.CreateCommand())
        {
            command.CommandText = "INSERT INTO ProjectsUsage (Name, Location, TimesOpened, LastUsedOn, LastOpenedScene, ContentExplorerState) "
                + "VALUES ('Island', 'C:/Island', 3, '2026-12-31 10:00:00', 'Main', '/Content')";
            _ = command.ExecuteNonQuery();
        }

        migrator.Migrate();

        var project = state.ProjectUsageRecords.Single();
        _ = (project.Name, project.Location, project.TimesOpened, project.ContentExplorerState).Should().Be(("Island", "C:/Island", 3, "/Content"));
        _ = HasLastScene(connection).Should().BeFalse();
    }

    /// <summary>The editor of before can use the database again after the way back.</summary>
    [TestMethod]
    public void Migrate_BackAgain_HasTheColumnOfTheLastScene()
    {
        using var connection = new SqliteConnection("Data Source=:memory:");
        connection.Open();
        using var state = new PersistentState(new DbContextOptionsBuilder<PersistentState>().UseSqlite(connection).Options);
        var migrator = state.GetService<IMigrator>();
        migrator.Migrate();

        migrator.Migrate(Before);

        _ = HasLastScene(connection).Should().BeTrue();
    }

    private static bool HasLastScene(SqliteConnection connection)
    {
        using var command = connection.CreateCommand();
        command.CommandText = "SELECT COUNT(*) FROM pragma_table_info('ProjectsUsage') WHERE name = 'LastOpenedScene'";
        return (long)command.ExecuteScalar()! == 1;
    }
}
