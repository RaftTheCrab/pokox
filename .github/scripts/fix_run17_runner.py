from pathlib import Path

path = Path(".github/scripts/apply_run17.py")
text = path.read_text()

old_anchor = '''    ''' + "'''" + '''      }
    }
    return out;
  }

  // Introspection for the banner, monitoring and the unit test.
''' + "'''" + ''',
'''
new_anchor = '''    ''' + "'''" + '''    return out;
  }

  // Introspection for the banner, monitoring and the unit test.
''' + "'''" + ''',
'''
old_replacement = '''    ''' + "'''" + '''      }
    }

    // Active sessions were advanced above, so only disconnected sessions can
'''
new_replacement = '''    ''' + "'''" + '''    // Active sessions were advanced above, so only disconnected sessions can
'''

if text.count(old_anchor) != 1:
    raise RuntimeError(f"expected one old host anchor in runner, found {text.count(old_anchor)}")
if text.count(old_replacement) != 1:
    raise RuntimeError(
        f"expected one old host replacement prefix in runner, found {text.count(old_replacement)}"
    )

text = text.replace(old_anchor, new_anchor, 1)
text = text.replace(old_replacement, new_replacement, 1)
path.write_text(text)
