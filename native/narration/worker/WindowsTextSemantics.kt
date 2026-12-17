package lgaed.narration.windows

import com.learngraphicsprogramming.app.narration.*
import org.json.JSONArray
import org.json.JSONObject
import java.security.MessageDigest
import java.util.IdentityHashMap

/** Request-local source provenance; no strings are classified by their value. */
internal object WindowsTextSemantics {
    data class Span(val start: Int, val end: Int, val text: String, val role: String, val reading: String)
    data class Field(val source: String, val spans: List<Span>)
    private val roles = setOf("prose","cpp","string","data","math","output","citation")
    private val readings = setOf("auto","natural","technical","characters")
    private val bound = ThreadLocal<IdentityHashMap<String,Field>?>()
    private val authored = ThreadLocal<IdentityHashMap<String,Boolean>?>()

    private fun keys(value: JSONObject) = value.keys().asSequence().toSet()
    private fun integer(value: Any?): Int {
        require(value is Int || value is Long) { "Semantic positions must be exact integers" }
        val result = (value as Number).toLong()
        require(result in 0..Int.MAX_VALUE.toLong()) { "Semantic position is outside its field" }
        return result.toInt()
    }
    private fun boundary(source: String, at: Int): Boolean = at in 0..source.length &&
        !(at > 0 && at < source.length && source[at - 1].isHighSurrogate() && source[at].isLowSurrogate())
    fun parse(source: String, value: JSONObject): Field {
        require(keys(value) == setOf("spans")) { "Unknown semantic field property" }
        require(source.toByteArray(Charsets.UTF_8).size <= 8 * 1024 * 1024) { "Semantic source is too large" }
        var scalar = 0
        while (scalar < source.length) {
            require(!source[scalar].isLowSurrogate()) { "Invalid semantic Unicode source" }
            if (source[scalar].isHighSurrogate()) {
                require(scalar + 1 < source.length && source[scalar + 1].isLowSurrogate()) { "Invalid semantic Unicode source" }
                scalar++
            }
            scalar++
        }
        val spans = value.getJSONArray("spans")
        require(spans.length() <= 100000) { "Too many semantic spans" }
        var previous = 0
        return Field(source,(0 until spans.length()).map { index ->
            val item = spans.getJSONObject(index)
            require(keys(item).all { it in setOf("start","end","text","role","reading") } &&
                keys(item).containsAll(setOf("start","end","text","role"))) { "Invalid semantic span properties" }
            val start = integer(item.get("start")); val end = integer(item.get("end"))
            val text = item.get("text") as? String ?: error("Semantic selection must be text")
            val role = item.get("role") as? String ?: error("Semantic role must be text")
            val reading = if (item.has("reading")) item.get("reading") as? String ?: error("Semantic reading must be text") else "auto"
            require(start >= previous && start < end && boundary(source,start) && boundary(source,end)
                && source.substring(start,end) == text && role in roles && reading in readings) { "Invalid exact semantic source range" }
            previous = end; Span(start,end,text,role,reading)
        })
    }
    fun lookup(source: String): Field? = bound.get()?.get(source)
    fun <T> withCurriculum(lesson: JSONObject, action: () -> T): T {
        val saved = bound.get(); val savedAuthored = authored.get();val values = IdentityHashMap<String,Field>()
        val publicSources = IdentityHashMap<String,Boolean>()
        fun bind(field: JSONObject, source: String) {
            val hash = MessageDigest.getInstance("SHA-256").digest(source.toByteArray(Charsets.UTF_8))
                .joinToString("") { "%02x".format(it.toInt() and 255) }
            require(field.get("sourceSha256") is String && field.getString("sourceSha256") == hash) { "Stale semantic field source" }
            val parsed = parse(source,JSONObject().put("spans",field.getJSONArray("spans")))
            val prior = values.put(source,parsed)
            require(prior == null || prior == parsed) { "Shared source object has conflicting semantic owners" }
        }
        try {
            val declaration = lesson.opt("textSemantics")
            if (lesson.has("textSemantics")) {
                require(declaration is JSONObject && keys(declaration).containsAll(setOf("version","fields")) &&
                        keys(declaration).all { it in setOf("version","fields","rootFields") } && integer(declaration.get("version")) == 1) {
                    "Invalid curricular text semantics"
                }
                val fields = declaration.getJSONArray("fields")
                val roots = WindowsSemanticFields.lesson(lesson)
                for (source in roots.values) publicSources[source] = true
                if (declaration.has("rootFields")) {
                    val rootFields = declaration.getJSONArray("rootFields")
                    val selected = mutableSetOf<String>()
                    require(fields.length() + rootFields.length() <= 100000) { "Too many curricular semantic fields" }
                    for (index in 0 until rootFields.length()) {
                        val field = rootFields.getJSONObject(index)
                        require(keys(field) == setOf("path","sourceSha256","spans")) { "Invalid root semantic field" }
                        val path = field.getString("path")
                        require(selected.add(path)) { "Duplicate root semantic field" }
                        val source = roots[path] ?: error("A root semantic pointer must own a supported public field")
                        bind(field,source)
                    }
                }
                if (fields.length() == 0) {bound.set(values);authored.set(publicSources);return action()}
                val layout = lesson.getJSONObject("stateLayout")
                require(integer(layout.get("version")) == 2) { "Semantic fields require their stable v2 owners" }
                val pages = lesson.getJSONArray("pages"); val current = layout.getJSONArray("current")
                val owners = mutableMapOf<String,JSONObject>()
                for (p in 0 until pages.length()) {
                    val blocks = pages.getJSONObject(p).getJSONArray("blocks")
                    val ids = current.getJSONObject(p).getJSONArray("blocks")
                    require(blocks.length() == ids.length()) { "Invalid semantic block ownership" }
                    for (b in 0 until blocks.length()) require(owners.put(ids.getString(b),blocks.getJSONObject(b)) == null) { "Duplicate semantic owner" }
                }
                val inventories = owners.mapValues { (_,block) -> WindowsSemanticFields.public(block) }
                for (inventory in inventories.values) for (source in inventory.values) publicSources[source] = true
                val seen = mutableSetOf<Pair<String,String>>()
                require(fields.length() <= 100000) { "Too many curricular semantic fields" }
                for (index in 0 until fields.length()) {
                    val field = fields.getJSONObject(index)
                    require(keys(field) == setOf("block","path","sourceSha256","spans")) { "Invalid curricular semantic field" }
                    val owner = field.getString("block"); val path = field.getString("path")
                    require(seen.add(owner to path) && path.startsWith('/') && path.length <= 4096) { "Invalid semantic field pointer" }
                    val source = inventories[owner]?.get(path) ?: error("A semantic pointer must own a supported public field")
                    bind(field,source)
                }
                for ((owner,block) in owners) {
                    val group = WindowsSemanticFields.feedbackOrigins(block,inventories.getValue(owner))
                    val selected = seen.filter { it.first == owner }.map { it.second }.toSet()
                    require(group.intersect(selected).isEmpty() || selected.containsAll(group)) { "Math feedback requires its complete semantic source group" }
                }
            }
            bound.set(values);authored.set(publicSources);return action()
        } finally {
            if (saved == null) bound.remove() else bound.set(saved)
            if (savedAuthored == null) authored.remove() else authored.set(savedAuthored)
        }
    }
    /** Preserve exact field provenance through the extractor's existing joins. */
    fun compose(parts: List<String>, separator: String): String {
        val result = parts.joinToString(separator)
        val values = bound.get() ?: return result
        if (parts.none { values.containsKey(it) }) return result
        require(parts.none { it.isNotBlank() && authored.get()?.containsKey(it) == true && !values.containsKey(it) }) {
            "A composed public field requires its complete semantic source group"
        }
        val spans = mutableListOf<Span>(); var offset = 0
        for ((index, part) in parts.withIndex()) {
            values[part]?.spans?.forEach { spans += it.copy(start=it.start+offset,end=it.end+offset) }
            offset += part.length + if (index + 1 < parts.size) separator.length else 0
        }
        values[result] = Field(result,spans); return result
    }
    /** The static data table owns one recording per header/value pair in row order. */
    fun caseTableFields(block: JSONObject): List<Field> {
        val spec = block.optJSONObject("simulation") ?: return emptyList()
        if (spec.optString("model") != "caseTableV1" || spec.optString("view") != "table") return emptyList()
        val columns = spec.getJSONArray("columns")
        val rows = spec.getJSONArray("rows")
        val headers = (0 until columns.length()).map { columns.getJSONObject(it).getString("header") }
        return buildList {
            for (row in 0 until rows.length()) {
                val cells = rows.getJSONObject(row).getJSONArray("cells")
                require(cells.length() == headers.size) { "Each case table row must match its columns" }
                for ((index, header) in headers.withIndex()) {
                    val value = cells.getString(index)
                    val prefix = "$header · "
                    val spans = lookup(header)?.spans.orEmpty() + lookup(value)?.spans.orEmpty().map {
                        it.copy(start=prefix.length+it.start,end=prefix.length+it.end)
                    }
                    add(Field(prefix+value,spans))
                }
            }
        }
    }
    /** Format the one visible unit placeholder without losing its source owner. */
    fun unitCaption(template: String, unit: String): String {
        val placeholders = Regex("%(?:1\\\$)?s").findAll(template).toList()
        require(placeholders.size == 1) { "A unit caption requires its one typed source placeholder" }
        val token = placeholders.single()
        val prefix = String.format(java.util.Locale.ROOT,template.substring(0,token.range.first))
        val suffix = String.format(java.util.Locale.ROOT,template.substring(token.range.last+1))
        return compose(listOf(prefix,unit,suffix),"")
    }
    /** Each entry is a separate RichEdit (or the inline field's own caption
     * region); joining them would manufacture recordings the reader never asks for. */
    fun nativeFieldSources(response: JSONObject): List<String> {
        val fields = response.optJSONArray("fields")
        val definitions = linkedMapOf<String,JSONObject>()
        for (index in 0 until (fields?.length() ?: 0)) {
            val field = fields!!.getJSONObject(index); definitions[field.getString("id")] = field
        }
        val result = mutableListOf<String>(); val used = mutableSetOf<String>()
        fun text(value: JSONObject, key: String) { (value.opt(key) as? String)?.takeIf(String::isNotEmpty)?.let(result::add) }
        fun field(id: String, inline: Boolean) {
            val value = definitions[id] ?: error("A displayed math field has no definition")
            require(used.add(id)) { "A mathematical template repeats the same field" }
            val fixed = value.optString("type","numeric") == "fixed"
            if (!inline || !fixed) text(value,"label")
            if (fixed) text(value,"text")
            text(value,"unit")
        }
        val segments = response.optJSONArray("segments")
        val rows = response.optJSONArray("rows")?.takeIf { response.optString("layout") == "table" && it.length() > 0 }
        when {
            segments != null -> for (index in 0 until segments.length()) {
                val segment = segments.getJSONObject(index)
                if (segment.has("field")) field(segment.getString("field"),true) else text(segment,"text")
            }
            rows != null -> {
                val headers = response.optJSONArray("headers")
                for (index in 0 until (headers?.length() ?: 0)) (headers!!.opt(index) as? String)?.let(result::add)
                for (rowIndex in 0 until rows.length()) {
                    val cells = rows.getJSONArray(rowIndex)
                    for (index in 0 until cells.length()) when (val cell = cells.get(index)) {
                        is JSONObject -> field(cell.getString("field"),false)
                        is String -> result += cell
                        is Number -> result += cell.toString()
                    }
                }
            }
            else -> definitions.keys.forEach { field(it,false) }
        }
        definitions.keys.filter { it !in used }.forEach { field(it,segments != null) }
        return result
    }
    private val feedbackLanguages = ThreadLocal<Pair<String,String>?>()
    fun <T> withNativeFeedback(uiLanguage: String, contentLanguage: String, action: () -> T): T {
        val previous = feedbackLanguages.get(); feedbackLanguages.set(uiLanguage to contentLanguage)
        return try { action() } finally {
            if (previous == null) feedbackLanguages.remove() else feedbackLanguages.set(previous)
        }
    }
    /** The actual successful native feedback is one region. Preparation omits
     * only its decoration icon, exactly like the direct plan frontend. */
    fun nativeCorrectFeedbackSpeech(block: JSONObject, includeIcon: Boolean = false): String {
        val (uiLanguage,contentLanguage) = feedbackLanguages.get() ?: error("Missing native feedback locale owners")
        val mathematical = block.optString("type").startsWith("math_")
        val original = if (mathematical) block.optJSONObject("feedback")?.opt("correct") as? String
            else block.opt("explanation") as? String
        val raw = original.orEmpty()
        val trim = if (mathematical) 0 else raw.indexOfFirst { it != '\r' && it != '\n' }.let { if (it < 0) raw.length else it }
        val included = if (mathematical) raw.isNotBlank() else trim < raw.length
        val heading = if (mathematical) MathLocaleResources.resolve("math_ui_correct_heading",emptyList(),contentLanguage)
            else "✓ " + if (uiLanguage.startsWith("es")) "Correcto" else "Correct"
        val prefix = heading + if (included) { if (mathematical) "\n" else "\n\n" } else ""
        val full = prefix + if (included) raw.substring(trim) else ""
        val icon = if (includeIcon) 0 else IncorrectFeedbackNarration.verdictIconPrefix(full)
        val speech = if (includeIcon) full else IncorrectFeedbackNarration.visibleSpeech(full)
        val descriptor = original?.let(::lookup)?.takeIf { !mathematical || included }
        if (descriptor != null) {
            val offset = prefix.length - icon
            val spans = if (!included) emptyList() else descriptor.spans.mapNotNull { span ->
                val first = maxOf(span.start,trim)
                if (first >= span.end) null else span.copy(start=offset+first-trim,end=offset+span.end-trim,text=raw.substring(first,span.end))
            }
            bound.get()?.set(speech,Field(speech,spans))
        }
        return speech
    }
    /** Match rich_text's complete inline delimiters over the original field,
     * before a semantic range can divide either delimiter or its contents. */
    private fun hiddenPresentation(field: Field): BooleanArray {
        val source = field.source
        val mathematics = BooleanArray(source.length)
        val links = BooleanArray(source.length)
        fun protect(first: Int, last: Int) { for (at in first until last) mathematics[at] = true }
        fun space(char: Char) = char in " \t\r\n\u000b\u000c\u00a0\u202f"
        var cursor = 0
        while (cursor < source.length) {
            var opening = when {
                source.startsWith("\\(",cursor) -> "\\("
                source.startsWith("\\[",cursor) -> "\\["
                source.startsWith("$$",cursor) -> "$$"
                source[cursor] == '$' -> "$"
                else -> ""
            }
            if (opening.isEmpty()) { cursor++; continue }
            var closing = when (opening) { "\\(" -> "\\)"; "\\[" -> "\\]"; else -> opening }
            var end = source.indexOf(closing,cursor + opening.length)
            if (opening == "$$" && end < 0) { opening = "$"; closing = "$"; end = source.indexOf('$',cursor + 1) }
            if (end < 0 || opening == "$" && (end == cursor + 1 ||
                    (cursor + 1 until end).any { source[it] == '\r' || source[it] == '\n' })) { cursor++; continue }
            protect(cursor,end + closing.length); cursor = end + closing.length
        }
        // Native mathematical spans protect their own notation even when the
        // author selects a natural rather than an automatic mathematical voice.
        for (span in field.spans) if (span.role == "math") protect(span.start,span.end)
        cursor = 0
        while (cursor < source.length) {
            if (!source.regionMatches(cursor,"http://",0,7,true) &&
                !source.regionMatches(cursor,"https://",0,8,true) &&
                !source.regionMatches(cursor,"www.",0,4,true)) { cursor++; continue }
            var end = cursor
            while (end < source.length && !space(source[end]) && source[end] != '`') end++
            for (at in cursor until end) links[at] = true
            cursor = end
        }
        val hidden = BooleanArray(source.length)
        cursor = 0
        while (cursor < source.length) {
            if (source[cursor] != '`' || mathematics[cursor] || links[cursor]) { cursor++; continue }
            val delimiter = if (source.startsWith("```",cursor)) "```" else "`"
            val end = source.indexOf(delimiter,cursor + delimiter.length)
            if (end < 0) { cursor += delimiter.length; continue }
            if ((cursor + delimiter.length until end).any { !space(source[it]) } &&
                (cursor until end).none { mathematics[it] }) {
                for (at in cursor until cursor + delimiter.length) hidden[at] = true
                for (at in end until end + delimiter.length) hidden[at] = true
            }
            cursor = end + delimiter.length
        }
        return hidden
    }
    /** Sentence envelopes may include adjacent hidden presentation, without
     * widening any spoken word or authored role. A shared delimiter run belongs
     * once to the first adjacent sentence in source order, never to both. */
    fun sourceEnvelopes(field: Field, owners: List<ReadingTextRange>): List<ReadingTextRange> {
        val hidden = hiddenPresentation(field)
        var previousEnd = 0
        return owners.mapIndexed { index, owner ->
            require(boundary(field.source,owner.start) && boundary(field.source,owner.endExclusive) &&
                owner.start < owner.endExclusive) { "Invalid original sentence envelope" }
            var first = owner.start
            var last = owner.endExclusive
            while (first > previousEnd && hidden[first - 1]) first--
            val nextStart = owners.getOrNull(index + 1)?.start ?: hidden.size
            while (last < nextStart && hidden[last]) last++
            previousEnd = maxOf(previousEnd,last)
            ReadingTextRange(first,last)
        }
    }
    /** One semantic frontend serves direct plans and anticipatory extraction. */
    fun projection(field: Field, language: NarrationLanguage): NarrationSourceProjection.Projection {
        val hidden = hiddenPresentation(field)
        data class Input(val mode: Int, var whitespaceGap: Boolean = false, val text: StringBuilder = StringBuilder(),
                         val owners: MutableList<ReadingTextRange> = mutableListOf())
        val inputs = mutableListOf<Input>()
        fun appendSource(start: Int, end: Int, role: String, reading: String, gap: Boolean = false) {
            val mode = when {
                reading == "characters" -> 3
                reading == "technical" || reading == "auto" && role in setOf("cpp","string") -> 1
                reading == "auto" && role == "math" -> 2
                else -> 0
            }
            var cursor = start
            while (cursor < end) {
                if (hidden[cursor]) { cursor++; continue }
                val width = Character.charCount(field.source.codePointAt(cursor))
                if (mode == 1 && inputs.size >= 2) {
                    val between = inputs.last()
                    val previous = inputs[inputs.lastIndex - 1]
                    if (previous.mode == 1 && between.mode == 0 && between.whitespaceGap && between.text.all(Char::isWhitespace)) {
                        previous.text.append(between.text); previous.owners += between.owners
                        inputs.removeAt(inputs.lastIndex)
                    }
                }
                val input = inputs.lastOrNull()?.takeIf { it.mode == mode } ?: Input(mode,gap).also(inputs::add)
                if (!gap) input.whitespaceGap = false
                val owner = ReadingTextRange(cursor,cursor + width)
                repeat(width) { input.text.append(field.source[cursor + it]); input.owners += owner }
                cursor += width
            }
        }
        var cursor = 0
        for (span in field.spans) {
            appendSource(cursor,span.start,"prose","natural",gap=true)
            appendSource(span.start,span.end,span.role,span.reading); cursor = span.end
        }
        appendSource(cursor,field.source.length,"prose","natural",gap=true)
        val output = StringBuilder().append(ManualEnglishSpeech.PREPARED)
        val owners = mutableListOf(ReadingTextRange(0,0))
        val boundedCharacters = field.spans.any { it.reading == "characters" }
        var preparedBytes = 3 // The existing prepared sentinel is one UTF-8 scalar.
        var previousMode = 0
        fun wordStart(char: Char) = char.isLetterOrDigit() || char.isSurrogate() || char == '_' || char == ManualEnglishSpeech.START
        fun wordEnd(char: Char) = char.isLetterOrDigit() || char.isSurrogate() || char == '_' || char == ManualEnglishSpeech.END
        for (input in inputs) {
            val source = input.text.toString()
            val piece = when (input.mode) {
                1 -> NarrationSourceProjection.semanticCode(source,language)
                2 -> NarrationSourceProjection.forLanguage(source,"inline",language) ?: error("Unprojectable mathematical semantic span")
                3 -> WindowsCharacterSpeech.projection(source,language)
                else -> NarrationSourceProjection.Projection(source,input.owners)
            }
            val prefix = if (piece.text.startsWith(ManualEnglishSpeech.PREPARED)) 1 else 0
            val body = piece.text.substring(prefix)
            if (body.isEmpty()) continue
            // Separate spoken words introduced at a mixed semantic boundary;
            // unchanged prose and its punctuation keep their exact spelling.
            val separate = output.length > 1 && (previousMode != 0 || input.mode != 0) && wordEnd(output.last()) && wordStart(body.first())
            if (boundedCharacters) {
                val extra = body.toByteArray(Charsets.UTF_8).size + if (separate) 1 else 0
                require(preparedBytes <= 8 * 1024 * 1024 - extra) { "Character reading exceeds the bounded prepared-text size" }
                preparedBytes += extra
            }
            if (separate) {
                output.append(' '); owners += ReadingTextRange(0,0)
            }
            output.append(body)
            owners += if (input.mode == 0) input.owners else piece.owners.drop(prefix).map { owner ->
                if (owner.endExclusive <= owner.start) ReadingTextRange(0,0) else {
                    require(owner.start >= 0 && owner.endExclusive <= input.owners.size) { "Invalid semantic preparation source range" }
                    ReadingTextRange(input.owners[owner.start].start,input.owners[owner.endExclusive - 1].endExclusive)
                }
            }
            previousMode = input.mode
        }
        return NarrationSourceProjection.Projection(output.toString(),owners)
    }
    fun prepared(field: Field, language: NarrationLanguage): String = projection(field,language).text
    /** Anticipation only, never part of the visible lesson/feedback script.
     * This inventory owns authored feedback strings, not validators, answers
     * or the result of a student's future execution. Both page-preparation
     * lanes use it. Runtime-dependent messages still come from the evaluator. */
    data class FeedbackGuide(val source: String, val semantics: Field?, val mode: String, val frame: Int? = null)
    /** Finite, already authored execution traces are a page audio inventory,
     * not new playback regions. Include every frame before publishing the page,
     * even if its controls currently display only one frame. Never enumerate
     * invented input data, evaluate an exercise, or expose a hidden solution.
     * Match the native simulation projections, including their exact semantics. */
    fun executionGuides(block: JSONObject): List<FeedbackGuide> {
        if (block.optString("type") != "simulation") return emptyList()
        val spec = block.optJSONObject("simulation") ?: return emptyList()
        if (spec.optString("model") != "executionTraceV1") return emptyList()
        val view = spec.optString("view", "walkthrough")
        val mode = block.optString("mathMode", "auto")
        val result = mutableListOf<FeedbackGuide>()
        var frame: Int? = null
        fun append(source: String, semantics: Field? = null, mathMode: String = mode) {
            if (source.isNotBlank()) result += FeedbackGuide(source, semantics, mathMode, frame)
        }
        fun objects(array: JSONArray?): List<JSONObject> =
            if (array == null) emptyList() else (0 until array.length()).map { array.getJSONObject(it) }
        fun value(variable: JSONObject, key: String): String? = variable.opt(key) as? String
        fun nativeLines(text: String): String = text.replace("\r\n", "\n").replace('\r', '\n')
        fun display(value: String?): String = when {
            value == null -> "fuera de alcance"
            value.isEmpty() -> "\"\" (cadena vacía)"
            value.all { it == ' ' } -> JSONObject.quote(value) +
                " (" + value.length + (if (value.length == 1) " espacio)" else " espacios)")
            value.all { it in " \t\r\n" } -> JSONObject.quote(value)
            else -> value
        }
        fun variableText(step: JSONObject): String =
            objects(step.optJSONArray("variables")).joinToString("\n") { variable ->
                variable.getString("name") + " · anterior: " + display(value(variable, "before")) +
                    " · actual: " + display(value(variable, "after"))
            }
        fun conditionText(step: JSONObject): String = step.optJSONObject("condition")?.let {
            it.getString("expression") + " → " + it.getBoolean("result")
        }.orEmpty()
        val fragments = objects(spec.optJSONArray("fragments"))
        val byId = fragments.associateBy { it.getString("id") }
        val steps = objects(spec.optJSONArray("steps"))
        fun fragment(step: JSONObject): JSONObject? = byId[step.optString("fragment")]
        fun fragmentText(step: JSONObject): String = fragment(step)?.let {
            it.getString("label") + " · línea " + it.optInt("line", 1) + " · " + it.getString("text")
        }.orEmpty()

        when (view) {
            "stepCard" -> for ((index, step) in steps.withIndex()) {
                frame = index
                for (variable in objects(step.optJSONArray("variables"))) {
                    val name = nativeLines(variable.getString("name"))
                    val before = value(variable, "before")
                    val after = value(variable, "after")
                    // Match the live reader by name, even if fields swap places.
                    val prior = if (index == 0) null else objects(steps[index - 1].optJSONArray("variables"))
                        .firstOrNull { nativeLines(it.getString("name")) == name }
                    if (prior != null && value(prior, "after") == after && (before == null || before == after)) continue
                    // The painted "Variable/Contador" and "Valor actual"
                    // captions are deliberately silent in the current reader.
                    if (after == null) {
                        val source = name + "\nFuera de alcance"
                        append(source, Field(source, emptyList()), "text")
                    } else {
                        val shown = nativeLines(after.ifEmpty { "“”" })
                        val prefix = name + "\n"
                        val transition = if (before != null && before != after)
                            "\n" + nativeLines(before.ifEmpty { "“”" }) + " → " + shown else ""
                        val source = prefix + shown + transition
                        val spans = if (shown.isEmpty()) emptyList() else listOf(
                            Span(prefix.length, prefix.length + shown.length, shown, "data", "technical"))
                        append(source, Field(source, spans), "text")
                    }
                }
                append(conditionText(step))
                val explanation = step.getString("explanation")
                append(explanation, lookup(explanation))
                // Step numbers, code fragments and accumulated console output
                // are silent in the current step-card playback contract.
            }
            "walkthrough", "fragment", "variables" -> for ((index, step) in steps.withIndex()) {
                val active = fragmentText(step)
                append("Paso activo " + (index + 1) + " de " + steps.size +
                    (if (active.isEmpty()) "" else " · " + active))
                val explanation = step.getString("explanation")
                append(explanation, lookup(explanation))
                if (view != "fragment") append(variableText(step))
                if (view == "walkthrough") {
                    val condition = conditionText(step)
                    if (condition.isNotEmpty()) append("Condición: " + condition)
                    val output = step.optString("output")
                    append(if (output.isEmpty()) "Consola acumulada (vacía)" else "Consola acumulada")
                    append(output)
                }
                if (index + 1 < steps.size) {
                    val next = fragmentText(steps[index + 1])
                    if (next.isNotEmpty()) append("Siguiente → " + next)
                }
            }
            "table" -> for ((index, step) in steps.withIndex()) {
                val active = fragment(step)
                val caption = if (active == null) step.getString("explanation")
                    else (index + 1).toString() + " · " + active.getString("label") + "\n" + active.getString("text")
                append((if (fragments.isEmpty()) "Caso" else "Paso e instrucción") + " · " + caption)
                append("Variables · " + variableText(step).ifEmpty { "—" })
                append("Condición · " + conditionText(step).ifEmpty { "—" })
                append("Consola acumulada · " + step.optString("output").ifEmpty { "(vacía)" })
            }
            "annotatedHeader" -> {
                append(spec.optString("code"))
                for (fragment in fragments) {
                    append(fragment.getString("label"))
                    append(fragment.optString("description"))
                }
            }
            "iterationTable", "outputTiles" -> {
                // Same finite loop summary as the native simulation model:
                // the output belongs to its actual iteration, never to an
                // inferred or hypothetical execution.
                data class Row(val value: String, val expression: String, val result: Boolean,
                    var written: String = "", var next: String? = null)
                data class Tile(val iteration: Int, var text: String = "")
                val rows = mutableListOf<Row>()
                val tiles = mutableListOf<Tile>()
                val counter = spec.optString("counter")
                var iteration = 0
                var inBody = false
                var previous = ""
                for (step in steps) {
                    val role = requireNotNull(fragment(step)).getString("role")
                    val actual = objects(step.optJSONArray("variables"))
                        .firstOrNull { it.getString("name") == counter }?.let { value(it, "after") }
                    when (role) {
                        "condition" -> {
                            val condition = step.getJSONObject("condition")
                            inBody = condition.getBoolean("result")
                            rows += Row(if (counter.isEmpty()) "" else requireNotNull(actual),
                                condition.getString("expression"), inBody)
                            if (inBody) iteration++
                        }
                        "update" -> {
                            require(inBody)
                            if (counter.isNotEmpty()) rows.last().next = requireNotNull(actual)
                        }
                        "body" -> require(inBody)
                        "exit" -> inBody = false
                    }
                    val output = step.optString("output")
                    require(output.startsWith(previous)) { "Non-accumulated execution output" }
                    val added = output.substring(previous.length)
                    if (added.isNotEmpty()) {
                        require(role == "body" || role == "exit")
                        if (inBody) rows.last().written += added
                        val turn = if (inBody) iteration else 0
                        if (tiles.lastOrNull()?.iteration != turn) tiles += Tile(turn)
                        tiles.last().text += added
                    }
                    previous = output
                }
                if (view == "iterationTable") {
                    for (header in listOf("Valor de " + counter, "Condición", "Escribe", "Nuevo " + counter)) append(header)
                    for (row in rows) {
                        append(row.value); append(row.expression); append(row.result.toString())
                        append(row.written.ifEmpty { "Nada" }); append(row.next ?: "Sin incremento")
                    }
                } else {
                    for (tile in tiles) {
                        append(tile.text); append(if (tile.iteration == 0) "Fuera" else "Vuelta " + tile.iteration)
                    }
                    append("Consola"); append(previous)
                }
            }
        }
        return result.distinct()
    }

    /** Native editor prompts and static verdicts are also page-owned audio.
     * The ordinary script already contains most captions; the caller removes
     * only identical supplemental recordings, not the original reading order. */
    fun nativePageGuides(block: JSONObject, uiLanguage: String, optionalBlanks: Boolean): List<FeedbackGuide> {
        val result = mutableListOf<FeedbackGuide>()
        val type = block.optString("type")
        val mode = block.optString("mathMode", "auto")
        fun tr(es: String, en: String, fr: String) = when {
            uiLanguage.startsWith("fr") -> fr
            uiLanguage.startsWith("en") -> en
            else -> es
        }
        fun append(source: String, field: Field? = null) {
            if (source.isNotBlank()) result += FeedbackGuide(source, field, mode)
        }
        if (type == "cpp_compiler") {
            val question = block.optString("question")
            append(question, lookup(question))
            append(tr("Editor de código C más más.", "C plus plus code editor.", "Éditeur de code C plus plus."))
            // A case can omit its explanation; the native editor still
            // publishes a verdict. Do not wait to generate these two words.
            append(tr("✓ Correcto", "✓ Correct", "✓ Correct"))
            append(tr("✗ Incorrecto", "✗ Incorrect", "✗ Incorrect"))
        }
        val exercise = type in setOf("fill_code", "inline_fill_code", "output_prediction", "order_code", "drag_fill_code")
        if (type == "code" || exercise) {
            val language = when (val authoredLanguage = block.optString("language")) {
                "", "cpp", "c++" -> tr("C más más", "C plus plus", "C plus plus")
                "cmake" -> "CMake"
                else -> authoredLanguage
            }
            append(if (type == "code") tr("Ejemplo de código ", "Example of ", "Exemple de code ") +
                language + tr(".", " code.", ".")
                else tr("Ejercicio de código ", "Code exercise in ", "Exercice de code ") + language + ".")
        }
        if (type == "order_code") {
            append(if (optionalBlanks) tr("Arrastra las líneas de código para ordenarlas. Puedes mover las tarjetas vacías si quieres dejar una línea en blanco.",
                "Drag the code lines to put them in order. You can move blank cards if you want to leave an empty line.",
                "Faites glisser les lignes de code pour les mettre dans l’ordre. Vous pouvez déplacer les cartes vides pour laisser une ligne blanche.")
            else tr("Arrastra las líneas de código hasta dejarlas en el orden correcto.",
                "Drag the code lines into the correct order.",
                "Faites glisser les lignes de code dans le bon ordre."))
        }
        if (type == "drag_fill_code") append(tr("Arrastra cada bloque de código hasta el espacio vacío correspondiente.",
            "Drag each code block into its matching empty slot.",
            "Faites glisser chaque bloc de code vers l’emplacement vide correspondant."))
        return result.distinct()
    }

    fun feedbackGuides(block: JSONObject, uiLanguage: String): List<FeedbackGuide> {
        val result = mutableListOf<FeedbackGuide>()
        val defaultReview = when {
            uiLanguage.startsWith("es") -> "Revisa tu respuesta e inténtalo de nuevo."
            uiLanguage.startsWith("fr") -> "Vérifie ta réponse et réessaie."
            else -> "Review your answer and try again."
        }
        fun append(source: Any?, correct: Boolean, mode: String, fallback: Boolean = false) {
            val raw = source as? String ?: if (fallback) defaultReview else return
            val trim = raw.indexOfFirst { it != '\r' && it != '\n' }.let { if (it < 0) raw.length else it }
            val body = if (!correct && fallback && raw.isBlank()) defaultReview else raw.substring(trim)
            val verdict = if (uiLanguage.startsWith("es")) {if (correct) "Correcto" else "Incorrecto"}
                else if (correct) "Correct" else "Incorrect"
            val prefix = (if (correct) "✓ " else "✗ ") + verdict + if (body.isEmpty()) "" else "\n\n"
            val full = prefix+body
            val field = lookup(raw)?.takeIf { body == raw.substring(trim) }?.let { authored ->
                Field(full,authored.spans.mapNotNull { span ->
                    val first = maxOf(span.start,trim)
                    if (first >= span.end) null else span.copy(start=prefix.length+first-trim,end=prefix.length+span.end-trim,text=raw.substring(first,span.end))
                })
            }
            result += FeedbackGuide(full,field,mode)
        }
        val ordinary = setOf("multiple_choice","fill_code","inline_fill_code","output_prediction","order_code","drag_fill_code")
        val type = block.optString("type")
        val mode = block.optString("mathMode","auto")
        if (type in ordinary) {
            // Include the exact native combined success region as well as
            // all possible authored rejection guides (not the chosen one).
            append(block.opt("explanation") as? String ?: "",true,mode)
            val reviews = block.opt("reviewFeedback")
            if (reviews is JSONArray) {
                for (i in 0 until reviews.length()) append(reviews.opt(i),false,mode,true)
            } else append(reviews,false,mode,true)
            append(defaultReview,false,mode)
        } else if (type == "cpp_compiler") {
            append(block.optJSONObject("compileCheck")?.opt("explanation"),true,mode)
            val cases = block.optJSONObject("outputCheck")?.optJSONArray("cases") ?: return result.distinct()
            for (caseIndex in 0 until cases.length()) {
                val case = cases.optJSONObject(caseIndex) ?: continue
                append(case.opt("explanation"),true,mode)
                val reviews = case.optJSONArray("reviewFeedback") ?: continue
                for (reviewIndex in 0 until reviews.length()) append(reviews.optJSONObject(reviewIndex)?.opt("text"),false,mode)
            }
        }
        return result.distinct()
    }
}
