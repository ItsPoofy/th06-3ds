#include "records/ResultScreen.hpp"
#include "records/ScoreFileValidation.hpp"
#include "core/FileSystem.hpp"
#include "gameplay/GameManager.hpp"
#include "core/Rng.hpp"
#include "core/utils.hpp"
#ifdef __3DS__
#include "practice/Session.hpp"
#endif
#include <cstring>
#include <cstdlib>

namespace
{
constexpr u32 DefaultMagic = 'DMYS';
constexpr char DefaultName[] = "Nanashi ";
}

ScoreDat *ResultScreen::OpenScore(const char *path)
{
    u8 *bytes;
    i32 bytesShifted;
    i32 fileLen;
    Th6k *decryptedFilePointer;
    i32 remainingData;
    i32 scoreListNodeSize;
    u16 checksum;
    u8 xorValue;
    i32 scoreDatSize;
    ScoreRaw *scoreRaw;
    ScoreDat *scoreDat;

    scoreDat = (ScoreDat *)malloc(sizeof(ScoreDat));
    const auto loadedScore = FileSystem::ReadFile(path, true);
    scoreRaw = (ScoreRaw *)loadedScore.data;
    if (scoreRaw == NULL)
    {
    FAILED_TO_READ:
        scoreDatSize = sizeof(ScoreRaw);
        scoreRaw = (ScoreRaw *)std::calloc(1, scoreDatSize);
        scoreRaw->dataOffset = sizeof(ScoreRaw);
        scoreRaw->fileLen = sizeof(ScoreRaw);
    }
    else
    {
        if (loadedScore.size < sizeof(ScoreRaw))
        {
            free(scoreRaw);
            goto FAILED_TO_READ;
        }

        remainingData = loadedScore.size - 2;
        checksum = 0;
        xorValue = 0;
        bytesShifted = 0;
        bytes = &scoreRaw->xorseed[1];

        while (0 < remainingData)
        {

            xorValue += bytes[0];
            xorValue = (xorValue & 0xe0) >> 5 | (xorValue & 0x1f) << 3;
            bytes[1] ^= xorValue;
            if (bytesShifted >= 2)
            {
                checksum += bytes[1];
            }
            bytes++;
            remainingData--;
            bytesShifted++;
        }
        if (scoreRaw->csum != checksum)
        {
            free(scoreRaw);
            goto FAILED_TO_READ;
        }
        if (!ValidateScoreFile(scoreRaw, loadedScore.size))
        {
            free(scoreRaw);
            goto FAILED_TO_READ;
        }
    }

    scoreDat->rawScoreFile = scoreRaw;

    scoreListNodeSize = sizeof(ScoreListNode);
    scoreDat->scores = (ScoreListNode *)std::malloc(scoreListNodeSize);
    scoreDat->scores->next = NULL;
    scoreDat->scores->data = NULL;
    scoreDat->scores->prev = NULL;
    return scoreDat;
}

u32 ResultScreen::GetHighScore(ScoreDat *scoreDat, ScoreListNode *node, u32 character, u32 difficulty)
{
    u32 score;
    u32 dataScore;
    i32 remainingSize;
    Hscr *highScore;
    ScoreRaw *scoreHeader;

    scoreHeader = scoreDat->rawScoreFile;

    if (node == NULL)
    {
        ResultScreen::FreeAllScores(scoreDat->scores);
        scoreDat->scores->next = NULL;
        scoreDat->scores->data = NULL;
        scoreDat->scores->prev = NULL;
    }

    remainingSize = scoreHeader->fileLen;
    highScore = (Hscr *)scoreHeader->ShiftBytes(scoreHeader->dataOffset);
    remainingSize -= scoreHeader->dataOffset;

    while (remainingSize > 0)
    {
        if (highScore->base.magic == HSCR_MAGIC && highScore->base.version == TH6K_VERSION &&
            highScore->character == character && highScore->difficulty == difficulty)
        {
            if (node != NULL)
            {
                ResultScreen::LinkScore(node, highScore);
            }
            else
            {
                ResultScreen::LinkScore(scoreDat->scores, highScore);
            }
        }

        remainingSize -= highScore->base.th6kLen;
        highScore = highScore->ShiftBytes(highScore->base.th6kLen);
    }
    if (scoreDat->scores->next != NULL)
    {
        if (scoreDat->scores->next->data->score > 1000000)
        {
            dataScore = scoreDat->scores->next->data->score;
        }
        else
        {
            dataScore = 1000000;
        }
        score = dataScore;
    }
    else
    {
        score = 1000000;
    }
    return score;
}

i32 ResultScreen::LinkScore(ScoreListNode *prevNode, Hscr *newScore)
{
    i32 scoresAmount;
    ScoreListNode *nextNode;
    i32 scoreNodeSize;

    scoresAmount = 0;
    while (prevNode->next != NULL)
    {
        if (prevNode->next->data != NULL && prevNode->next->data->score <= newScore->score)
        {
            break;
        }
        prevNode = prevNode->next;
        scoresAmount++;
    }
    nextNode = prevNode->next;
    scoreNodeSize = sizeof(ScoreListNode);

    prevNode->next = (ScoreListNode *)std::malloc(scoreNodeSize);
    prevNode->next->prev = prevNode;
    prevNode = prevNode->next;
    prevNode->data = newScore;
    prevNode->next = nextNode;
    return scoresAmount;
}

void ResultScreen::FreeAllScores(ScoreListNode *scores)
{
    ScoreListNode *next;
    scores = scores->next;
    while (scores != NULL)
    {
        next = scores->next;
        free(scores);
        scores = next;
    }
}

ZunResult ResultScreen::ParseCatk(ScoreDat *scoreDat, Catk *outCatk)
{

    i32 cursor;
    Catk *parsedCatk;
    const ScoreRaw *header;
    header = scoreDat->rawScoreFile;

    if (outCatk == NULL)
    {
        return ZUN_ERROR;
    }

    parsedCatk = (Catk *)header->ShiftBytes(header->dataOffset);
    cursor = header->fileLen - header->dataOffset;
    while (cursor > 0)
    {
        if (parsedCatk->base.magic == CATK_MAGIC && parsedCatk->base.version == TH6K_VERSION)
        {
            if (parsedCatk->idx >= CATK_NUM_CAPTURES)
                break;

            outCatk[parsedCatk->idx] = *parsedCatk;
        }
        cursor -= parsedCatk->base.th6kLen;
        parsedCatk = (Catk *)&parsedCatk->name[parsedCatk->base.th6kLen - 0x18];
    }
    return ZUN_SUCCESS;
}

ZunResult ResultScreen::ParseClrd(ScoreDat *scoreDat, Clrd *outClrd)
{
    i32 cursor;
    Clrd *parsedClrd;
    const ScoreRaw *header;
    i32 characterShotType;
    i32 difficulty;
    header = scoreDat->rawScoreFile;

    if (outClrd == NULL)
    {
        return ZUN_ERROR;
    }

    for (characterShotType = 0; characterShotType < CLRD_NUM_CHARACTERS; characterShotType++)
    {
        memset(&outClrd[characterShotType], 0, sizeof(Clrd));

        outClrd[characterShotType].base.magic = CLRD_MAGIC;
        outClrd[characterShotType].base.unkLen = sizeof(Clrd);
        outClrd[characterShotType].base.th6kLen = sizeof(Clrd);
        outClrd[characterShotType].base.version = TH6K_VERSION;
        outClrd[characterShotType].characterShotType = characterShotType;

        for (difficulty = 0; difficulty < ARRAY_SIZE_SIGNED(outClrd[0].difficultyClearedWithoutRetries); difficulty++)
        {
            outClrd[characterShotType].difficultyClearedWithRetries[difficulty] = 1;
            outClrd[characterShotType].difficultyClearedWithoutRetries[difficulty] = 1;
        }
    }

    parsedClrd = (Clrd *)header->ShiftBytes(header->dataOffset);
    cursor = header->fileLen - header->dataOffset;
    while (cursor > 0)
    {
        if (parsedClrd->base.magic == CLRD_MAGIC && parsedClrd->base.version == TH6K_VERSION)
        {
            if (parsedClrd->characterShotType >= CLRD_NUM_CHARACTERS)
                break;

            outClrd[parsedClrd->characterShotType] = *parsedClrd;
        }
        cursor -= parsedClrd->base.th6kLen;
        parsedClrd = (Clrd *)(((u8 *)&parsedClrd->base) + parsedClrd->base.th6kLen);
    }
    return ZUN_SUCCESS;
}

ZunResult ResultScreen::ParsePscr(ScoreDat *scoreDat, Pscr *outClrd)
{
    i32 cursor;
    Pscr *parsedPscr;
    const ScoreRaw *header;
    i32 stage;
    i32 character;
    i32 difficulty;
    header = scoreDat->rawScoreFile;
    Pscr *pscr;

    if (outClrd == NULL)
    {
        return ZUN_ERROR;
    }

    for (pscr = outClrd, character = 0; character < PSCR_NUM_CHARS_SHOTTYPES; character++)
    {
        for (stage = 0; stage < PSCR_NUM_STAGES; stage++)
        {
            for (difficulty = 0; difficulty < PSCR_NUM_DIFFICULTIES; difficulty++, pscr++)
            {

                std::memset(pscr, 0, sizeof(Pscr));

                pscr->base.magic = PSCR_MAGIC;
                pscr->base.unkLen = sizeof(Pscr);
                pscr->base.th6kLen = sizeof(Pscr);
                pscr->base.version = 16;
                pscr->character = character;
                pscr->difficulty = difficulty;
                pscr->stage = stage;
            }
        }
    }

    parsedPscr = (Pscr *)header->ShiftBytes(header->dataOffset);
    cursor = header->fileLen - header->dataOffset;

    while (cursor > 0)
    {
        if (parsedPscr->base.magic == PSCR_MAGIC && parsedPscr->base.version == TH6K_VERSION)
        {
            pscr = parsedPscr;
            if (pscr->character >= PSCR_NUM_CHARS_SHOTTYPES || pscr->difficulty >= PSCR_NUM_DIFFICULTIES ||
                pscr->stage >= PSCR_NUM_STAGES)
                break;

            outClrd[pscr->character * 6 * 4 + pscr->stage * 4 + pscr->difficulty] = *pscr;
        }
        cursor -= parsedPscr->base.th6kLen;
        parsedPscr = parsedPscr->ShiftBytes(parsedPscr->base.th6kLen);
    }
    return ZUN_SUCCESS;
}

void ResultScreen::ReleaseScoreDat(ScoreDat *scoreDat)
{
    ScoreListNode *scores;
    ResultScreen::FreeAllScores(scoreDat->scores);
    scores = scoreDat->scores;
    free(scores);
    free(scoreDat->rawScoreFile);
    free(scoreDat);
}

void ResultScreen::WriteScore(ResultScreen *resultScreen)
{
#ifdef __3DS__
    if (g_GameManager.isInPracticeMode && !Practice::Current().SavesPoints())
        return;
#endif

    u8 *fileBuffer;
    u8 originalByte;
    i32 fileBufferSize;
    ScoreRaw *scoreRaw;
    i32 characterSlot;
    u8 xorValue;
    i32 remainingSize;
    i32 shotType;
    i32 stage;
    const Pscr *pscr;
    Catk *catk;
    Clrd *clrd;
    i32 character;
    const ScoreListNode *currentCharacter;
    i32 sizeOfFile;
    u8 *bytes;
    i32 difficulty;

    sizeOfFile = 0;

    fileBufferSize = SCORE_DAT_FILE_BUFFER_SIZE;
    fileBuffer = (u8 *)malloc(fileBufferSize);

    std::memcpy(fileBuffer + sizeOfFile, resultScreen->scoreDat->rawScoreFile, sizeof(ScoreRaw));

    sizeOfFile += sizeof(ScoreRaw);
    resultScreen->fileHeader.magic = TH6K_MAGIC;
    resultScreen->fileHeader.unkLen = sizeof(Th6k);
    resultScreen->fileHeader.th6kLen = sizeof(Th6k);
    resultScreen->fileHeader.version = TH6K_VERSION;

    std::memcpy(fileBuffer + sizeOfFile, &resultScreen->fileHeader, sizeof(Th6k));
    sizeOfFile += sizeof(Th6k);

    for (difficulty = 0; difficulty < HSCR_NUM_DIFFICULTIES; difficulty++)
    {

        for (character = 0; character < HSCR_NUM_CHARS_SHOTTYPES; character++)
        {
            currentCharacter = resultScreen->scores[difficulty][character].next;
            characterSlot = 0;
            for (;;)
            {
                if (currentCharacter != NULL)
                {

                    if (currentCharacter->data->base.magic == HSCR_MAGIC)
                    {
                        currentCharacter->data->character = character;
                        currentCharacter->data->difficulty = difficulty;
                        currentCharacter->data->base.unkLen = sizeof(Hscr);
                        currentCharacter->data->base.th6kLen = sizeof(Hscr);
                        currentCharacter->data->base.version = TH6K_VERSION;
                        currentCharacter->data->base.unk_9 = 0;
                        std::memcpy(fileBuffer + sizeOfFile, currentCharacter->data, sizeof(Hscr));
                        sizeOfFile += sizeof(Hscr);
                    }
                    currentCharacter = currentCharacter->next;
                    characterSlot++;

                    if (characterSlot >= HSCR_NUM_SCORES_SLOTS)
                    {
                        break;
                    }
                    else
                    {
                        continue;
                    }
                };
                break;
            };
        }
    };

    clrd = g_GameManager.clrd;
    for (difficulty = 0; difficulty < CLRD_NUM_CHARACTERS; difficulty++, clrd++)
    {
        clrd->base.magic = CLRD_MAGIC;
        clrd->base.unkLen = sizeof(Clrd);
        clrd->base.th6kLen = sizeof(Clrd);
        clrd->base.version = TH6K_VERSION;
        std::memcpy(fileBuffer + sizeOfFile, clrd, sizeof(Clrd));

        sizeOfFile += sizeof(Clrd);
    }
    catk = &g_GameManager.catk[0];
    for (difficulty = 0; difficulty < CATK_NUM_CAPTURES; difficulty++, catk++)
    {
        if (catk->base.magic == CATK_MAGIC)
        {
            catk->idx = difficulty;
            catk->base.unkLen = sizeof(Catk);
            catk->base.th6kLen = sizeof(Catk);
            catk->base.version = TH6K_VERSION;
            std::memcpy(fileBuffer + sizeOfFile, catk, sizeof(Catk));
            sizeOfFile += sizeof(Catk);
        }
    }
    pscr = &g_GameManager.pscr[0][0][0];
    for (difficulty = 0; difficulty < PSCR_NUM_DIFFICULTIES; difficulty++)
    {
        for (stage = 0; stage < PSCR_NUM_STAGES; stage++)
        {
            for (shotType = 0; shotType < PSCR_NUM_CHARS_SHOTTYPES; shotType++, pscr++)
            {
                if (pscr->score != 0)
                {
                    std::memcpy(fileBuffer + sizeOfFile, pscr, sizeof(Pscr));
                    sizeOfFile += sizeof(Pscr);
                }
            }
        }
    }
    scoreRaw = (ScoreRaw *)fileBuffer;
    scoreRaw->dataOffset = sizeof(Pscr);
    scoreRaw->fileLen = sizeOfFile;
    scoreRaw->csum = 0;

    scoreRaw->xorseed[1] = g_Rng.GetRandomU16InRange(0x100);
    scoreRaw->unk[0] = g_Rng.GetRandomU16InRange(0x100);
    scoreRaw->unk_8 = 0x10;

    for (remainingSize = 4; remainingSize < sizeOfFile; remainingSize++)
    {
        scoreRaw->csum += fileBuffer[remainingSize];
    }
    xorValue = 0;
    originalByte = 0;

    bytes = (u8 *)scoreRaw->ShiftOneByte();
    remainingSize = sizeOfFile;

    remainingSize -= 2;
    xorValue = bytes[0];

    while (remainingSize > 0)
    {
        originalByte = bytes[1];
        xorValue = (xorValue & 0xe0) >> 5 | (xorValue & 0x1f) << 3;
        bytes[1] ^= xorValue;
        xorValue += originalByte;
        bytes++;
        remainingSize--;
    }
    FileSystem::WriteDataToFile("score.dat", fileBuffer, sizeOfFile);
    std::free(fileBuffer);
}

i32 ResultScreen::LinkScoreEx(Hscr *out, i32 difficulty, i32 character)
{
    return ResultScreen::LinkScore(&this->scores[difficulty][character], out);
}

void ResultScreen::FreeScore(i32 difficulty, i32 character)
{
    ResultScreen::FreeAllScores(&this->scores[difficulty][character]);
}

void ResultScreen::LoadScores()
{
    int i, characterShot, slot;
    for (i = 0; i < HSCR_NUM_DIFFICULTIES; i++)
    {
        for (characterShot = 0; characterShot < HSCR_NUM_CHARS_SHOTTYPES; characterShot++)
        {
            for (slot = 0; slot < HSCR_NUM_SCORES_SLOTS; slot++)
            {
                this->defaultScore[i][characterShot][slot].score = 1000000 - slot * 100000;
                this->defaultScore[i][characterShot][slot].base.magic = DefaultMagic;
                this->defaultScore[i][characterShot][slot].difficulty = i;
                this->defaultScore[i][characterShot][slot].base.version = TH6K_VERSION;
                this->defaultScore[i][characterShot][slot].base.unkLen = sizeof(Hscr);
                this->defaultScore[i][characterShot][slot].base.th6kLen = sizeof(Hscr);
                this->defaultScore[i][characterShot][slot].stage = 1;
                this->defaultScore[i][characterShot][slot].base.unk_9 = 0;

                this->LinkScoreEx(this->defaultScore[i][characterShot] + slot, i, characterShot);

                std::strcpy(this->defaultScore[i][characterShot][slot].name, DefaultName);
            }
        }
    }

    this->lastBestScoresCursor = 0;
    this->scoreDat = ResultScreen::OpenScore("score.dat");

    for (i = 0; i < HSCR_NUM_DIFFICULTIES; i++)
    {
        for (characterShot = 0; characterShot < HSCR_NUM_CHARS_SHOTTYPES; characterShot++)
        {
            ResultScreen::GetHighScore(this->scoreDat, &this->scores[i][characterShot], characterShot, i);
        }
    }

    if (this->resultScreenState != RESULT_SCREEN_STATE_WRITING_HIGHSCORE_NAME &&
        this->resultScreenState != RESULT_SCREEN_STATE_EXIT)
    {
        ParseCatk(this->scoreDat, g_GameManager.catk);
        ParseClrd(this->scoreDat, g_GameManager.clrd);
        ParsePscr(this->scoreDat, (Pscr *)g_GameManager.pscr);
    }

    if (this->resultScreenState == RESULT_SCREEN_STATE_EXIT &&
#ifdef __3DS__
        Practice::Current().SavesPoints() &&
#endif
        g_GameManager.currentStage >= 1 && g_GameManager.currentStage <= PSCR_NUM_STAGES &&
        g_GameManager.difficulty < PSCR_NUM_DIFFICULTIES &&
        g_GameManager.pscr[g_GameManager.CharacterShotType()][g_GameManager.currentStage - 1][g_GameManager.difficulty]
                .score < g_GameManager.score)
    {
        g_GameManager.pscr[g_GameManager.CharacterShotType()][g_GameManager.currentStage - 1][g_GameManager.difficulty]
            .score = g_GameManager.score;
    }
}
