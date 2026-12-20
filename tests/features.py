"""Sirius 1.2 feature and regression tests (isolated database directories)."""
from pathlib import Path
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()


def run(path, script, success=True, console=False, extension='.sirius'):
    if console:
        result = subprocess.run([str(binary)], input=script, cwd=path, text=True,
                                capture_output=True, timeout=30)
    else:
        file = path / ('test' + extension)
        file.write_text(script, encoding='utf-8')
        result = subprocess.run([str(binary), str(file)], cwd=path, text=True,
                                capture_output=True, timeout=30)
    assert (result.returncode == 0) == success, (script, result.stdout, result.stderr)
    assert result.returncode >= 0, (script, result.stderr)
    return result


def rows(output):
    return [[x.strip() for x in line.strip().strip('|').split('|')]
            for line in output.splitlines() if line.startswith('|')]


base = """CREATE DATABASE d; USE d;
CREATE TABLE t (id INT PRIMARY KEY, label STRING UNIQUE, name STRING NOT NULL);
INSERT INTO t VALUES (1,'one','a'), (2,NULL,'b'), (3,NULL,'c');
"""
queries = [
    ('primary lookup', 'SELECT id FROM t WHERE id = 2;', [['ID'], ['2']]),
    ('indexed miss', 'SELECT id FROM t WHERE id = 99;', [['ID']]),
    ('unique lookup', "SELECT id FROM t WHERE label = 'one';", [['ID'], ['1']]),
    ('numeric comparison fallback', 'SELECT id FROM t WHERE id = 2.0;', [['ID'], ['2']]),
    ('null unique scan', 'SELECT id FROM t WHERE label IS NULL;', [['ID'], ['2'], ['3']]),
    ('delete index rebuild', 'DELETE FROM t WHERE id = 1; SELECT id FROM t WHERE id = 2;', [['ID'], ['2']]),
    ('delete reinsert', "DELETE FROM t WHERE id = 1; INSERT INTO t VALUES (1,'one','new'); SELECT name FROM t WHERE id = 1;", [['NAME'], ['new']]),
    ('indexed update', 'UPDATE t SET id = 10 WHERE id = 1; SELECT id FROM t WHERE id = 10;', [['ID'], ['10']]),
    ('indexed update old key', 'UPDATE t SET id = 10 WHERE id = 1; SELECT id FROM t WHERE id = 1;', [['ID']]),
    ('unique update null', "UPDATE t SET label = NULL WHERE id = 1; SELECT id FROM t WHERE label = 'one';", [['ID']]),
    ('unindexed update', "UPDATE t SET name = 'new' WHERE id = 1; SELECT name FROM t WHERE id = 1;", [['NAME'], ['new']]),
    ('alter column shifts index', 'ALTER TABLE t DROP COLUMN label; SELECT id FROM t WHERE id = 2;', [['ID'], ['2']]),
    ('alter new column', 'ALTER TABLE t ADD COLUMN extra INT; SELECT id FROM t WHERE id = 2;', [['ID'], ['2']]),
    ('rename indexed column', 'RENAME COLUMN id TO newid FROM t; SELECT newid FROM t WHERE newid = 2;', [['NEWID'], ['2']]),
    ('left join constraints not propagated', 'CREATE TABLE u (ref INT PRIMARY KEY); INSERT INTO u VALUES (1); SELECT id,ref FROM t LEFT JOIN u ON t.id = u.ref ORDER BY id;', [['ID','REF'], ['1','1'], ['2','NULL'], ['3','NULL']]),
    ('single quote escapes', "INSERT INTO t VALUES (4,'x','It''s;-- fine'); SELECT name FROM t WHERE id = 4;", [['NAME'], ["It's;-- fine"]]),
    ('clear index', 'TRUNCATE TABLE t; SELECT id FROM t WHERE id = 1;', [['ID']]),
]
for name, query, expected in queries:
    with tempfile.TemporaryDirectory() as tmp:
        actual = rows(run(Path(tmp), base + query).stdout)
        assert actual == expected, (name, actual, expected)
        print('PASS', name)

invalid = [
    "INSERT INTO t VALUES (1,'new','x');",
    "INSERT INTO t VALUES (NULL,'new','x');",
    "INSERT INTO t VALUES (4,'one','x');",
    "INSERT INTO t VALUES (4,'new',NULL);",
    "INSERT INTO t VALUES (4,'new','x'),(4,'other','y');",
    "UPDATE t SET id = 1 WHERE id = 2;",
    "UPDATE t SET id = 10 WHERE id > 0;",
    "UPDATE t SET name = NULL WHERE id = 1;",
    "UPDATE t SET label = 'one' WHERE id = 2;",
    "CREATE TABLE u (a INT PRIMARY KEY, b INT PRIMARY KEY);",
]
for query in invalid:
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp), base + query, False)
        print('PASS rejected', query)

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    run(path, base + 'SAVE;', extension='.sql')
    assert rows(run(path, 'USE d; SELECT id FROM t WHERE id = 2;').stdout) == [['ID'], ['2']]
    run(path, "USE d; INSERT INTO t VALUES (1,'new','x');", False)
    run(path, "USE d; INSERT INTO t VALUES (4,'new',NULL);", False)
    # Corrupted file with repeated primary key must not be loaded.
    data = path / 'databases/D/data/T.dat'
    data.write_text(data.read_text() + '1,"other","d"\n')
    run(path, 'USE d;', False)
    print('PASS persistent constraints and corrupted data rejection')

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    # The console catches failed statements and executes subsequent statements.
    result = run(path, base + "\nINSERT INTO t VALUES (4,'x','a'),(1,'y','b');\n"
                 "UPDATE t SET id = 9 WHERE id > 0;\n.timer on\nSELECT COUNT(*)\nFROM t;\nSAVE;\n.exit\n", console=True)
    assert result.stderr.count('UNIQUE constraint') == 2, result.stderr
    assert ['3'] in rows(result.stdout), result.stdout
    assert 'Time:' in result.stdout and '...>' in result.stdout, result.stdout
    assert rows(run(path, 'USE d; SELECT id FROM t ORDER BY id;').stdout) == [['ID'],['1'],['2'],['3']]
    print('PASS interactive recovery, multiline input, timing, atomic constraint rejection')

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    script = 'CREATE DATABASE d; USE d; CREATE TABLE t (x DOUBLE UNIQUE); INSERT INTO t VALUES (-0.0); SELECT x FROM t WHERE x = 0.0;'
    assert rows(run(path, script + ' SAVE;').stdout) == [['X'], ['-0']]
    run(path, 'USE d; INSERT INTO t VALUES (0.0);', False)
    print('PASS signed zero index equivalence')

print(f'Passed {len(queries) + len(invalid) + 3} feature scenarios')
