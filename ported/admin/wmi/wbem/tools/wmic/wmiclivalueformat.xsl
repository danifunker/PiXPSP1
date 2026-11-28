<?xml version="1.0"?>
<!--
  PiXP: this format of WMIC as an XSLT 1.0 stylesheet (XP's is in the XSL of Internet Explorer 5, which the
  msxml3 of this port, Wine's, does not transform: see wmiclitableformat.xsl). A line NAME=VALUE for each
  property, an empty line before each and between the instances, as the white space of XP's templates gives.
-->
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
<!-- (the output as csv.xsl of XP has it, which is XSLT 1.0 and prints: with method="text" the processor of
     Wine's msxml3 gave WMIC an empty result, 2026-11-27. Lines end with a line feed, which the serializer
     writes as it is; a carriage return it would write as a character reference) -->
<xsl:output encoding="utf-8" omit-xml-declaration="yes"/>
<!-- (the end of a line, from an attribute: MSXML loads a stylesheet without the text nodes that are white space
     alone, so an xsl:text that holds only a line end is empty when the processor sees it) -->
<xsl:variable name="nl" select="'&#10;'"/>
<xsl:template match="/"><xsl:value-of select="$nl"/><xsl:apply-templates select="//INSTANCE"/><xsl:value-of select="$nl"/></xsl:template>
<xsl:template match="INSTANCE"><xsl:value-of select="$nl"/><xsl:apply-templates select="PROPERTY"/><xsl:value-of select="$nl"/></xsl:template>
<xsl:template match="PROPERTY"><xsl:value-of select="$nl"/><xsl:value-of select="@NAME"/>=<xsl:value-of select="VALUE"/></xsl:template>
</xsl:stylesheet>
