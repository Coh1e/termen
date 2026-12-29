// Let the test disconnect a real client before the command can start.
termen.writeFile("waiting", "1");
const deadline = Date.now() + 3000;
while (termen.readTextFile("release") !== "go") {
    if (Date.now() >= deadline) throw Error("client did not release startup gate");
}
termen.writeFile("released", "1");
