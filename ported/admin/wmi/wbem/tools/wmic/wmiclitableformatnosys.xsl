<?xml version="1.0"?>
<!--
  PiXP: this format of WMIC as an XSLT 1.0 stylesheet.

  XP's is written in the XSL of Internet Explorer 5 (xmlns:xsl="http://www.w3.org/TR/WD-xsl") with VBScript
  functions that MSXML runs as it applies the templates (DispIt1, DispIt2: the widths of the columns, the
  padding). The MSXML of this port is Wine's msxml3, whose transformations are XSLT 1.0 without script: with
  XP's stylesheet WMIC printed "compilation error: element stylesheet" and no result (2026-11-27). This one
  writes what the script wrote: the names of the properties of the first instance as the heads of the columns,
  then a line for each instance, every column as wide as its longest text and two blanks.
  As the script of this variant: no property whose name begins with "_", and a column __Server of the node
  of each result where there is more than one.
-->
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
<!-- (the output as csv.xsl of XP has it, which is XSLT 1.0 and prints: with method="text" the processor of
     Wine's msxml3 gave WMIC an empty result, 2026-11-27. Lines end with a line feed, which the serializer
     writes as it is; a carriage return it would write as a character reference) -->
<xsl:output encoding="utf-8" omit-xml-declaration="yes"/>
<!-- (the end of a line, from an attribute: MSXML loads a stylesheet without the text nodes that are white space
     alone, so an xsl:text that holds only a line end is empty when the processor sees it) -->
<xsl:variable name="nl" select="'&#10;'"/>
<xsl:variable name="blanks" select="'                                                                                                                                                                                                        '"/>
<xsl:variable name="first" select="(//INSTANCE)[1]"/>
<xsl:variable name="server" select="count(//RESULTS) &gt; 1"/>
<xsl:variable name="cols" select="$first/PROPERTY[not(starts-with(@NAME, '_'))]"/>

<!-- the widths of the columns, five digits each, in the order of the columns -->
<xsl:variable name="widths">
  <xsl:for-each select="$cols">
    <xsl:variable name="name" select="@NAME"/>
    <xsl:variable name="head" select="string-length(@NAME)"/>
    <xsl:variable name="longest">
      <xsl:for-each select="//INSTANCE/PROPERTY[@NAME = $name]">
        <xsl:sort select="string-length(.)" data-type="number" order="descending"/>
        <xsl:if test="position() = 1"><xsl:value-of select="string-length(.)"/></xsl:if>
      </xsl:for-each>
    </xsl:variable>
    <xsl:choose>
      <xsl:when test="number($longest) &gt; $head"><xsl:value-of select="format-number($longest, '00000')"/></xsl:when>
      <xsl:otherwise><xsl:value-of select="format-number($head, '00000')"/></xsl:otherwise>
    </xsl:choose>
  </xsl:for-each>
</xsl:variable>
<xsl:variable name="serverwidth">
  <xsl:variable name="longest">
    <xsl:for-each select="//RESULTS">
      <xsl:sort select="string-length(@NODE)" data-type="number" order="descending"/>
      <xsl:if test="position() = 1"><xsl:value-of select="string-length(@NODE)"/></xsl:if>
    </xsl:for-each>
  </xsl:variable>
  <xsl:choose>
    <xsl:when test="number($longest) &gt; 8"><xsl:value-of select="$longest"/></xsl:when>
    <xsl:otherwise>8</xsl:otherwise>
  </xsl:choose>
</xsl:variable>

<!-- a text and the blanks that bring it to a width, and two more -->
<xsl:template name="cell">
  <xsl:param name="text"/>
  <xsl:param name="width"/>
  <xsl:value-of select="$text"/>
  <xsl:call-template name="pad"><xsl:with-param name="n" select="$width - string-length($text) + 2"/></xsl:call-template>
</xsl:template>
<xsl:template name="pad">
  <xsl:param name="n"/>
  <xsl:choose>
    <xsl:when test="$n &gt; 200"><xsl:value-of select="$blanks"/><xsl:call-template name="pad"><xsl:with-param name="n" select="$n - 200"/></xsl:call-template></xsl:when>
    <xsl:when test="$n &gt; 0"><xsl:value-of select="substring($blanks, 1, $n)"/></xsl:when>
  </xsl:choose>
</xsl:template>

<xsl:template match="/">
  <xsl:if test="$first">
    <xsl:if test="$server"><xsl:call-template name="cell"><xsl:with-param name="text" select="'__Server'"/><xsl:with-param name="width" select="$serverwidth"/></xsl:call-template></xsl:if>
    <xsl:for-each select="$cols">
      <xsl:call-template name="cell"><xsl:with-param name="text" select="string(@NAME)"/><xsl:with-param name="width" select="number(substring($widths, (position() - 1) * 5 + 1, 5))"/></xsl:call-template>
    </xsl:for-each>
    <xsl:value-of select="$nl"/>
    <xsl:for-each select="//INSTANCE">
      <xsl:variable name="row" select="."/>
      <xsl:if test="$server"><xsl:call-template name="cell"><xsl:with-param name="text" select="string(ancestor::RESULTS[1]/@NODE)"/><xsl:with-param name="width" select="$serverwidth"/></xsl:call-template></xsl:if>
      <xsl:for-each select="$cols">
        <xsl:variable name="name" select="@NAME"/>
        <xsl:call-template name="cell"><xsl:with-param name="text" select="string($row/PROPERTY[@NAME = $name])"/><xsl:with-param name="width" select="number(substring($widths, (position() - 1) * 5 + 1, 5))"/></xsl:call-template>
      </xsl:for-each>
      <xsl:value-of select="$nl"/>
    </xsl:for-each>
  </xsl:if>
</xsl:template>
</xsl:stylesheet>
