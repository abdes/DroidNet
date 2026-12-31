// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Config;

/// <summary>
///     Provides helper factory methods for constructing <see cref="Result{T}"/> instances.
/// </summary>
/// <remarks>
///     Use <see cref="Ok{T}(T)"/> to create a successful result and <see cref="Fail{T}(Exception)"/>
///     to create a failed result containing an <see cref="Exception"/>.
/// </remarks>
public static class Result
{
    /// <summary>
    ///     Creates a successful result containing the specified value.
    /// </summary>
    /// <typeparam name="T">The type of the successful result value.</typeparam>
    /// <param name="value">The value to wrap in a successful result.</param>
    /// <returns>A <see cref="Result{T}"/> in the successful state containing the provided value.</returns>
    public static Result<T> Ok<T>(T value) => new(value, error: null);

    /// <summary>
    ///     Creates a failed result containing the specified error.
    /// </summary>
    /// <typeparam name="T">The type of the successful result value.</typeparam>
    /// <param name="error">The error to wrap in the failed result.</param>
    /// <returns>A <see cref="Result{T}"/> in the failed state containing the provided error.</returns>
    public static Result<T> Fail<T>(Exception error) => new(default, error);
}
