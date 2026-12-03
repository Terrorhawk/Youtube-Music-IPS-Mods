"""Compile the UTF-8 catalogue without changing any source files."""
import json
import re

LANGUAGES = ("en", "nl", "de", "fr")
FORMAT = re.compile(r"%(?:\d+\$)?[-+ #0]*(?:\d+)?(?:\.\d+)?(?:lu|ld|@|f|d|s)")


def load_catalog(path):
    catalog = json.loads(path.read_text(encoding="utf-8"))
    for key, translations in catalog.items():
        if not translations.get("en"):
            raise ValueError(f"Missing English fallback: {key}")
        signature = FORMAT.findall(translations["en"])
        for language, value in translations.items():
            if language not in LANGUAGES:
                raise ValueError(f"Unknown language: {language}")
            if value is not None and FORMAT.findall(value) != signature:
                raise ValueError(f"Format mismatch: {key}/{language}")
    return catalog


def objc_string(value):
    return "@" + json.dumps(value, ensure_ascii=False)


def render(catalog):
    entries = []
    for key, translations in sorted(catalog.items()):
        values = [translations.get(lang) or translations["en"] for lang in LANGUAGES]
        entries.append(f"        {objc_string(key)}: @[{', '.join(map(objc_string, values))}]")
    return '''// Generated catalogue. Do not edit; see localization/strings.json.
#pragma once
static NSString *IPSL(NSString *key) {
    static NSDictionary *table;
    static NSUInteger language;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSString *code = [NSLocale.preferredLanguages.firstObject.lowercaseString
            componentsSeparatedByCharactersInSet:
                [NSCharacterSet characterSetWithCharactersInString:@"-_"]].firstObject;
        language = [code isEqual:@"nl"] ? 1 : [code isEqual:@"de"] ? 2 : [code isEqual:@"fr"] ? 3 : 0;
        table = @{
''' + ",\n".join(entries) + '''
        };
    });
    NSArray *values = table[key];
    return values ? values[language] : @"Unknown status";
}
'''


def translation(catalog, key, language):
    """The same fallback rule used by the compiled catalogue; useful for checks."""
    language = language.lower().replace("_", "-").split("-")[0]
    values = catalog[key]
    return values.get(language) or values["en"]
