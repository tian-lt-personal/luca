using System.Diagnostics;

// A deliberately tiny experiment, not a LUCA parser, type checker, or verifier.
if (args.Length != 1 || args[0] is not ("good" or "bad-proof" or "bad-ir" or "assumption" or "bad-cpp"))
{
    Console.Error.WriteLine("Usage: BoolSpike good|bad-proof|bad-ir|assumption|bad-cpp");
    return 2;
}

string mode = args[0];
Expr flip = mode == "bad-ir"
    ? new If(new Input(), new Literal(true), new Literal(true))
    : new If(new Input(), new Literal(false), new Literal(true));
// Deliberately corrupt just the C++ translation in this negative control.
Expr cppFlip = mode == "bad-cpp"
    ? new If(new Input(), new Literal(true), new Literal(true))
    : flip;

string proof = mode switch
{
    "bad-proof" => "Proof. intros []; exact I. Qed.",
    "assumption" => "Proof. exact inherited_claim. Qed.",
    _ => "Proof. intros []; reflexivity. Qed."
};
string assumption = mode == "assumption"
    ? "Lemma flip_twice_claim : forall b : bool, flip (flip b) = b. Admitted.\n" +
      "Lemma inherited_claim : forall b : bool, flip (flip b) = b. Proof. exact flip_twice_claim. Qed.\n"
    : "";

string directory = Path.Combine(Path.GetTempPath(), "luca-bool-spike-" + Guid.NewGuid().ToString("N"));
Directory.CreateDirectory(directory);
string rocqFile = Path.Combine(directory, "slice.v");
string cppFile = Path.Combine(directory, "slice.cpp");
string executable = Path.Combine(directory, "slice");

File.WriteAllText(rocqFile, $$"""
    Definition flip (b : bool) : bool := {{EmitRocq(flip)}}.
    {{assumption}}Theorem flip_twice : forall b : bool, flip (flip b) = b.
    {{proof}}
    Print Assumptions flip_twice.

    """);
File.WriteAllText(cppFile, $$"""
    #include <initializer_list>
    bool flip(bool b) { return {{EmitCpp(cppFlip)}}; }
    int main() {
        for (bool b : {false, true}) {
            if (flip(b) != !b || flip(flip(b)) != b) return 1;
        }
        return 0;
    }

    """);

Console.WriteLine($"Artifacts: {directory}");
try
{
    var rocq = await Run(Environment.GetEnvironmentVariable("LUCA_SPIKE_ROCQ") ?? "rocq",
        "compile", "-native-compiler", "no", rocqFile);
    Console.Write(rocq.Output);
    Console.Error.Write(rocq.Error);
    if (rocq.ExitCode != 0)
    {
        Console.Error.WriteLine("FAIL: Rocq compilation failed");
        return 1;
    }
    // This exact-output check only covers the single theorem and pinned experiment.
    // It is not a general-purpose assumption auditor.
    if (rocq.Output.Trim() != "Closed under the global context")
    {
        Console.Error.WriteLine("FAIL: assumptions audit failed");
        return 1;
    }

    var compilation = await Run(Environment.GetEnvironmentVariable("LUCA_SPIKE_CXX") ?? "c++",
        "-std=c++23", "-Wall", "-Wextra", "-Werror", cppFile, "-o", executable);
    Console.Write(compilation.Output);
    Console.Error.Write(compilation.Error);
    if (compilation.ExitCode != 0)
    {
        Console.Error.WriteLine("FAIL: C++ compilation failed");
        return 1;
    }

    var execution = await Run(executable);
    Console.Write(execution.Output);
    Console.Error.Write(execution.Error);
    if (execution.ExitCode != 0)
    {
        Console.Error.WriteLine("FAIL: generated program failed");
        return 1;
    }
    Console.WriteLine("PASS: Rocq theorem and C++ examples");
    return 0;
}
catch (Exception exception) when (exception is System.ComponentModel.Win32Exception or IOException)
{
    Console.Error.WriteLine($"FAIL: could not run tool: {exception.Message}");
    return 1;
}

static string EmitRocq(Expr expression) => expression switch
{
    Input => "b",
    Literal literal => literal.Value ? "true" : "false",
    If conditional => $"(if {EmitRocq(conditional.Condition)} then {EmitRocq(conditional.Then)} else {EmitRocq(conditional.Else)})",
    _ => throw new InvalidOperationException("Unknown expression")
};

static string EmitCpp(Expr expression) => expression switch
{
    Input => "b",
    Literal literal => literal.Value ? "true" : "false",
    If conditional => $"({EmitCpp(conditional.Condition)} ? {EmitCpp(conditional.Then)} : {EmitCpp(conditional.Else)})",
    _ => throw new InvalidOperationException("Unknown expression")
};

static async Task<(int ExitCode, string Output, string Error)> Run(string fileName, params string[] arguments)
{
    var start = new ProcessStartInfo(fileName)
    {
        UseShellExecute = false,
        RedirectStandardOutput = true,
        RedirectStandardError = true
    };
    foreach (string argument in arguments)
        start.ArgumentList.Add(argument);
    using var process = Process.Start(start) ?? throw new IOException($"Could not start {fileName}");
    Task<string> output = process.StandardOutput.ReadToEndAsync();
    Task<string> error = process.StandardError.ReadToEndAsync();
    await process.WaitForExitAsync();
    return (process.ExitCode, await output, await error);
}

abstract record Expr;
sealed record Input : Expr;
sealed record Literal(bool Value) : Expr;
sealed record If(Expr Condition, Expr Then, Expr Else) : Expr;
