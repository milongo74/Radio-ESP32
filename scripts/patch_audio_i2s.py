from pathlib import Path

Import("env")


def patch_audio_i2s():
    libdeps_dir = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env.subst("$PIOENV")
    audio_cpp = libdeps_dir / "ESP32-audioI2S" / "src" / "Audio.cpp"
    if not audio_cpp.exists():
        print(f"[patch_audio_i2s] WARN: {audio_cpp} not found yet, skipping")
        return

    text = audio_cpp.read_text(encoding="utf-8")
    marker = "reinterpret_cast<const uint8_t*>(m_outBuff.get()) + m_plCh.count"
    if marker in text:
        print("[patch_audio_i2s] Audio.cpp already patched")
        return

    old_block = (
        "i2swrite:\n"
        "#ifdef SR_48K\n"
        "    m_plCh.err = i2s_channel_write(m_i2s_tx_handle, m_samplesBuff48K.get() + m_plCh.count, m_validSamples * m_plCh.sampleSize, &m_plCh.i2s_bytesConsumed, 50);\n"
        "#else\n"
        "    m_plCh.err = i2s_channel_write(m_i2s_tx_handle, m_outBuff.get() + m_plCh.count, m_validSamples * m_plCh.sampleSize, &m_plCh.i2s_bytesConsumed, 20);\n"
        "    //     AUDIO_LOG_INFO(\"m_validSamples %i, m_outBuff1[0] %i\", m_validSamples, m_outBuff1[0]);\n"
        "#endif\n"
        "    if (!(m_plCh.err == ESP_OK || m_plCh.err == ESP_ERR_TIMEOUT)) goto exit;\n"
        "    m_validSamples -= m_plCh.i2s_bytesConsumed / m_plCh.sampleSize;\n"
        "    m_plCh.count += m_plCh.i2s_bytesConsumed / 2;\n"
    )

    new_block = (
        "i2swrite:\n"
        "#ifdef SR_48K\n"
        "    m_plCh.err = i2s_channel_write(m_i2s_tx_handle, m_samplesBuff48K.get() + m_plCh.count, m_validSamples * m_plCh.sampleSize, &m_plCh.i2s_bytesConsumed, 50);\n"
        "#else\n"
        "    m_plCh.err = i2s_channel_write(m_i2s_tx_handle, reinterpret_cast<const uint8_t*>(m_outBuff.get()) + m_plCh.count, m_validSamples * m_plCh.sampleSize, &m_plCh.i2s_bytesConsumed, 50);\n"
        "    //     AUDIO_LOG_INFO(\"m_validSamples %i, m_outBuff1[0] %i\", m_validSamples, m_outBuff1[0]);\n"
        "#endif\n"
        "    if (!(m_plCh.err == ESP_OK || m_plCh.err == ESP_ERR_TIMEOUT)) goto exit;\n"
        "    m_validSamples -= m_plCh.i2s_bytesConsumed / m_plCh.sampleSize;\n"
        "#ifdef SR_48K\n"
        "    m_plCh.count += m_plCh.i2s_bytesConsumed / 2;\n"
        "#else\n"
        "    m_plCh.count += m_plCh.i2s_bytesConsumed;\n"
        "#endif\n"
    )

    # Handle CRLF or LF line endings
    crlf = "\r\n" in text
    if crlf:
        old_block_match = old_block.replace("\n", "\r\n")
        new_block_match = new_block.replace("\n", "\r\n")
    else:
        old_block_match = old_block
        new_block_match = new_block

    if old_block_match not in text:
        raise RuntimeError(f"[patch_audio_i2s] Target block not found in {audio_cpp}")

    audio_cpp.write_text(text.replace(old_block_match, new_block_match, 1), encoding="utf-8")
    print("[patch_audio_i2s] Patched Audio.cpp i2s_channel_write byte-offset bug")


patch_audio_i2s()
