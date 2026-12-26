// Let the test disconnect a real client before the command can start.
termole.writeFile("waiting", "1");
const deadline = Date.now() + 3000;
while (termole.readTextFile("release") !== "go") {
    if (Date.now() >= deadline) throw Error("client did not release startup gate");
}
termole.writeFile("released", "1");
