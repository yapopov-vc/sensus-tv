.pragma library
// SPDX-License-Identifier: GPL-3.0-or-later
// URL helpers. ES5 only: the head unit runs Qt 5.1.

function parse(url) {
    var m = /^([a-zA-Z][a-zA-Z0-9+.\-]*):\/\/([^\/?#]*)([^?#]*)(\?[^#]*)?(#.*)?$/.exec(url || "");
    if (!m)
        return null;
    var hostPort = m[2];
    var at = hostPort.lastIndexOf("@");
    if (at >= 0)
        hostPort = hostPort.substring(at + 1);
    var host = hostPort, port = "";
    var colon = hostPort.lastIndexOf(":");
    if (colon >= 0 && hostPort.indexOf("]") < colon) {
        host = hostPort.substring(0, colon);
        port = hostPort.substring(colon + 1);
    }
    var scheme = m[1].toLowerCase();
    return {
        scheme: scheme,
        host: host.toLowerCase(),
        port: port ? parseInt(port, 10) : (scheme === "https" ? 443 : scheme === "http" ? 80 : 0),
        path: m[3] || "/",
        query: m[4] || "",
        fragment: m[5] || ""
    };
}

function resolve(base, ref) {
    ref = (ref || "").replace(/^\s+|\s+$/g, "");
    if (/^[a-zA-Z][a-zA-Z0-9+.\-]*:/.test(ref))
        return ref;
    var b = parse(base);
    if (!b)
        return ref;
    var origin = b.scheme + "://" + (/^[^\/?#]*/.exec(base.replace(/^[^:]+:\/\//, ""))[0]);
    if (ref.indexOf("//") === 0)
        return b.scheme + ":" + ref;
    if (ref.charAt(0) === "/")
        return origin + ref;
    if (ref.charAt(0) === "?")
        return origin + b.path + ref;
    var dir = b.path.substring(0, b.path.lastIndexOf("/") + 1);
    var parts = (dir + ref).split("/");
    var out = [];
    for (var i = 0; i < parts.length; i++) {
        var p = parts[i];
        if (p === ".")
            continue;
        if (p === "..") {
            if (out.length > 1)
                out.pop();
            continue;
        }
        out.push(p);
    }
    return origin + out.join("/");
}

// "*.example.com" matches example.com and every subdomain; "name.*" matches name under any
// top-level domain (one or two labels, e.g. name.ru, name.co.uk).
function hostMatches(host, pattern) {
    host = (host || "").toLowerCase();
    pattern = (pattern || "").toLowerCase();
    var head = "^", tail = "$";
    if (pattern.indexOf("*.") === 0) {
        head = "^(.+\\.)?";
        pattern = pattern.substring(2);
    }
    if (endsWith(pattern, ".*")) {
        tail = "\\.[a-z0-9\\-]+(\\.[a-z0-9\\-]+)?$";
        pattern = pattern.substring(0, pattern.length - 2);
    }
    return new RegExp(head + escapeRe(pattern) + tail).test(host);
}

function hostMatchesAny(host, patterns) {
    for (var i = 0; i < (patterns || []).length; i++)
        if (hostMatches(host, patterns[i]))
            return true;
    return false;
}

function endsWith(s, tail) {
    return s.length >= tail.length && s.substring(s.length - tail.length) === tail;
}

function escapeRe(s) {
    return s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
}

function looksLikeUrl(s) {
    var u = parse(s);
    return !!u && (u.scheme === "http" || u.scheme === "https") && u.host.length > 0 && u.host.indexOf(".") > 0;
}
