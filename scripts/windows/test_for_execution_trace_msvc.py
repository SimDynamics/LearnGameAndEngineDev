"""Check the two copyable loop examples with an x64 MSVC developer shell."""

import json
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
EXAMPLE = ROOT / "docs/examples/for_execution_trace_lesson.json"


def run_program(folder, name, body):
    source = folder / (name + ".cpp")
    source.write_text(body, encoding="utf-8")
    standard = json.loads((ROOT / "toolchains/windows.versions.json").read_bytes())["cpp"]["msvcStandardOption"]
    subprocess.run(["cl", "/nologo", standard, "/EHsc", "/utf-8", source.name],
                   cwd=folder, check=True, timeout=60)
    return subprocess.run([folder / (name + ".exe")], cwd=folder, capture_output=True, check=True, timeout=10)


def measured_program(spec):
    fragments = {item["id"]: item["text"] for item in spec["fragments"]}
    code = spec["code"]
    # Each probe observes the operation where it executes. In particular, the
    # header's increment may appear before the body in the source file.
    replacements = {
        "inicio": 'int i{event("inicio", 0)}',
        "prueba": 'condition(i, ' + fragments["prueba"] + ')',
        "cuerpo": fragments["cuerpo"] + ' event("cuerpo", i);',
        "incremento": 'event("incremento", ' + fragments["incremento"] + ')',
        "fin": fragments["fin"] + ' report("fin", "-", "-");',
    }
    for name, replacement in replacements.items():
        token = fragments[name]
        if code.count(token) != 1:
            raise ValueError(f"Expected one {name} instruction: {token}")
        code = code.replace(token, replacement, 1)
    helpers = r'''
#include <iostream>
#include <sstream>
#include <string>
std::ostringstream output;
void report(const char* id, std::string value, const char* check) {
    std::cerr << id << '|' << value << '|' << check << '|' << output.str() << '\n';
}
int event(const char* id, int i) {
    report(id, std::to_string(i), "-");
    return i;
}
bool condition(int i, bool result) {
    report("prueba", std::to_string(i), result ? "true" : "false");
    return result;
}
int main() {
    auto* sink = std::cout.rdbuf(output.rdbuf());
'''
    return helpers + code + '\n    std::cout.rdbuf(sink);\n    std::cout << output.str();\n}'


class ReferenceLoops(unittest.TestCase):
    def test_execution_matches_authored_steps(self):
        pages = json.loads(EXAMPLE.read_bytes())["pages"]
        self.assertEqual(len(pages), 2)
        with tempfile.TemporaryDirectory(prefix="lgaed-for-msvc-") as work:
            folder = Path(work)
            for page, limit, stdout in zip(pages, (4, 0), (b"0:1:2:3:Fin", b"Fin"), strict=True):
                spec = next(block["simulation"] for block in page["blocks"] if block["type"] == "simulation")
                with self.subTest(limit=limit):
                    plain = run_program(folder, f"plain{limit}", "#include <iostream>\nint main() {\n" + spec["code"] + "\n}")
                    self.assertEqual((plain.stdout, plain.stderr), (stdout, b""))
                    measured = run_program(folder, f"measured{limit}", measured_program(spec))
                    self.assertEqual(measured.stdout, plain.stdout)
                    events = [line.split("|") for line in measured.stderr.decode("ascii").splitlines()]
                    self.assertEqual(sum(e[0] == "prueba" for e in events), limit + 1)
                    self.assertEqual(sum(e[0] == "cuerpo" for e in events), limit)
                    self.assertEqual(len(events), len(spec["steps"]))
                    previous_value = None
                    for event, step in zip(events, spec["steps"], strict=True):
                        result = step.get("condition", {}).get("result")
                        flag = "-" if result is None else str(result).lower()
                        variable, = step["variables"]
                        self.assertEqual((variable["name"], variable.get("before")), ("i", previous_value))
                        self.assertEqual(event, [step["fragment"], variable.get("after", "-"), flag, step["output"]])
                        if result is not None:
                            self.assertEqual(step["condition"]["expression"], f"{event[1]} < {limit}")
                        previous_value = event[1]
                    print(f"i < {limit}: pasos={len(events)}, comprobaciones={limit+1}, cuerpos={limit}, stdout={plain.stdout!r}")


if __name__ == "__main__":
    unittest.main()
