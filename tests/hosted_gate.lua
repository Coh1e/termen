local fs = require("termen").fs
fs.write_file("waiting", "1")
while fs.read_text_file("release") ~= "go" do end
fs.write_file("released", "1")
return {}
